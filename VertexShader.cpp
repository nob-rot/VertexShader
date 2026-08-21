#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <algorithm>
#include "VertexShader.h"
#include "resource.h"

static HMODULE g_hModule = NULL;

static const char* g_CommonPreamble = R"(
cbuffer PS_CONSTANTBUFFER : register(b0)
{
    float FX_Time;
    float FX_SongPosBeats;
    float FX_Width;
    float FX_Height;
    float FX_Beats_on;
    float FX_params_on;
    float FX_param1;
    float FX_param2;
    float FX_param3;
    float FX_param4;
    float FX_param5;
    float FX_VertexCount;
    float FX_BlackAlpha;
    float FX_DrawAlpha;
    float FX_TopologyMode;
    float FX_Zoom;
    float FX_HueShift;
    float FX_PointSize;
    float FX_AudioLevel;
    float FX_BlackReveal;
    float FX_BackgroundR;
    float FX_BackgroundG;
    float FX_BackgroundB;
    float FX_BackgroundOpacity;
};

Texture2D<float> sound : register(t0);
SamplerState soundSampler : register(s0);

struct VS_OUTPUT { float4 pos : SV_Position; float4 color : COLOR0; };

float3 hsv2rgb(float3 c)
{
    float4 K = float4(1.0, 2.0 / 3.0, 1.0 / 3.0, 3.0);
    float3 p = abs(frac(c.xxx + K.xyz) * 6.0 - K.www);
    return c.z * lerp(K.xxx, saturate(p - K.xxx), c.y);
}

float3 rgb2hsv(float3 c)
{
    float4 K = float4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);
    float4 p = lerp(float4(c.bg, K.wz), float4(c.gb, K.xy), step(c.b, c.g));
    float4 q = lerp(float4(p.xyw, c.r), float4(c.r, p.yzx), step(p.x, c.r));
    float d = q.x - min(q.w, q.y);
    float e = 1.0e-10;
    return float3(abs(q.z + (q.w - q.y) / (6.0 * d + e)), d / (q.x + e), q.x);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t);
float4 GetColor(uint logicalIndex, float vertexCount, float t);

uint ResolveVertexIndex(uint vertexId, uint mode, uint vertexCount)
{
    if (mode == 3)
        return vertexId % max(vertexCount, 1);

    if (mode == 5)
    {
        uint triIndex = vertexId / 3;
        uint corner = vertexId % 3;
        if (corner == 0) return 0;
        return triIndex + corner;
    }

    return vertexId;
}

VS_OUTPUT vs_main(uint vertexId : SV_VertexID)
{
    VS_OUTPUT output;
    float t = (FX_Beats_on > 0.5f) ? FX_SongPosBeats : FX_Time;
    uint mode = (uint)round(FX_TopologyMode);
    uint vcount = (uint)max(FX_VertexCount, 1.0f);
    uint logicalIndex = ResolveVertexIndex(vertexId, mode, vcount);

    float4 pos = GetPosition(logicalIndex, FX_VertexCount, t);
    float4 col = GetColor(logicalIndex, FX_VertexCount, t);

    pos.xy *= FX_Zoom;

    float3 hsv = rgb2hsv(max(col.rgb, 0.0f));
    hsv.x = frac(hsv.x + FX_HueShift);
    col.rgb = hsv2rgb(hsv);

    output.pos = pos;
    output.color = float4(col.rgb, saturate(FX_DrawAlpha) * saturate(col.a));
    return output;
}
)";

static const char* g_SharedPixelShaderSource = R"(
cbuffer PS_CONSTANTBUFFER : register(b0)
{
    float FX_Time; float FX_SongPosBeats; float FX_Width; float FX_Height;
    float FX_Beats_on; float FX_params_on; float FX_param1; float FX_param2;
    float FX_param3; float FX_param4; float FX_param5; float FX_VertexCount;
    float FX_BlackAlpha; float FX_DrawAlpha; float FX_TopologyMode;
    float FX_Zoom; float FX_HueShift; float FX_PointSize; float FX_AudioLevel;
    float FX_BlackReveal;
    float FX_BackgroundR; float FX_BackgroundG; float FX_BackgroundB; float FX_BackgroundOpacity;
};
struct PS_INPUT { float4 pos : SV_Position; float4 color : COLOR0; };
float4 ps_main(PS_INPUT input) : SV_TARGET
{
    return float4(input.color.rgb, saturate(input.color.a));
}
)";

static const char* g_CompositePS_Source = R"(
cbuffer PS_CONSTANTBUFFER : register(b0)
{
    float FX_Time; float FX_SongPosBeats; float FX_Width; float FX_Height;
    float FX_Beats_on; float FX_params_on; float FX_param1; float FX_param2;
    float FX_param3; float FX_param4; float FX_param5; float FX_VertexCount;
    float FX_BlackAlpha; float FX_DrawAlpha; float FX_TopologyMode; float FX_Zoom;
    float FX_HueShift; float FX_PointSize; float FX_AudioLevel; float FX_BlackReveal;
    float FX_BackgroundR; float FX_BackgroundG; float FX_BackgroundB; float FX_BackgroundOpacity;
};

Texture2D texShader : register(t0);
Texture2D texHost   : register(t1);

struct PS_INPUT { float4 pos : SV_Position; };

float4 ps_composite(PS_INPUT input) : SV_TARGET
{
    int3 loc = int3(input.pos.xy, 0);
    float4 shaderCol = texShader.Load(loc);
    float4 hostCol   = texHost.Load(loc);

    if (FX_BlackReveal > 0.5f)
    {
        float maxRGB = max(shaderCol.r, max(shaderCol.g, shaderCol.b));
        if (maxRGB <= 0.003f)
        {
            return hostCol;
        }
    }

    // Blend offscreen shader layer over captured host frame based on alpha
    float3 finalRGB = lerp(hostCol.rgb, shaderCol.rgb, shaderCol.a);
    return float4(finalRGB, hostCol.a);
}
)";

static const char* g_PointSizeGS_Source = R"(
cbuffer PS_CONSTANTBUFFER : register(b0)
{
    float FX_Time; float FX_SongPosBeats; float FX_Width; float FX_Height;
    float FX_Beats_on; float FX_params_on; float FX_param1; float FX_param2;
    float FX_param3; float FX_param4; float FX_param5; float FX_VertexCount;
    float FX_BlackAlpha; float FX_DrawAlpha; float FX_TopologyMode;
    float FX_Zoom; float FX_HueShift; float FX_PointSize; float FX_AudioLevel;
    float FX_BlackReveal;
};
struct GS_INOUT { float4 pos : SV_Position; float4 color : COLOR0; };

[maxvertexcount(4)]
void gs_main(point GS_INOUT input[1], inout TriangleStream<GS_INOUT> outStream)
{
    float sx = (2.0f * FX_PointSize) / max(FX_Width, 1.0f);
    float sy = (2.0f * FX_PointSize) / max(FX_Height, 1.0f);

    GS_INOUT v;
    v.color = input[0].color;
    v.pos = input[0].pos + float4(-sx, -sy, 0, 0); outStream.Append(v);
    v.pos = input[0].pos + float4(-sx,  sy, 0, 0); outStream.Append(v);
    v.pos = input[0].pos + float4( sx, -sy, 0, 0); outStream.Append(v);
    v.pos = input[0].pos + float4( sx,  sy, 0, 0); outStream.Append(v);
    outStream.RestartStrip();
}
)";

static const char* g_BackgroundVS_Source = R"(
cbuffer PS_CONSTANTBUFFER : register(b0)
{
    float FX_Time; float FX_SongPosBeats; float FX_Width; float FX_Height;
    float FX_Beats_on; float FX_params_on; float FX_param1; float FX_param2;
    float FX_param3; float FX_param4; float FX_param5; float FX_VertexCount;
    float FX_BlackAlpha; float FX_DrawAlpha; float FX_TopologyMode; float FX_Zoom;
    float FX_HueShift; float FX_PointSize; float FX_AudioLevel; float FX_BlackReveal;
    float FX_BackgroundR; float FX_BackgroundG; float FX_BackgroundB; float FX_BackgroundOpacity;
};
struct BG_OUT { float4 pos : SV_Position; };
BG_OUT bg_vs(uint vertexId : SV_VertexID)
{
    BG_OUT o;
    float2 p[4] = { float2(-1,-1), float2(-1,1), float2(1,-1), float2(1,1) };
    o.pos = float4(p[vertexId], 0, 1);
    return o;
}
)";

static const char* g_BackgroundPS_Source = R"(
cbuffer PS_CONSTANTBUFFER : register(b0)
{
    float FX_Time; float FX_SongPosBeats; float FX_Width; float FX_Height;
    float FX_Beats_on; float FX_params_on; float FX_param1; float FX_param2;
    float FX_param3; float FX_param4; float FX_param5; float FX_VertexCount;
    float FX_BlackAlpha; float FX_DrawAlpha; float FX_TopologyMode; float FX_Zoom;
    float FX_HueShift; float FX_PointSize; float FX_AudioLevel; float FX_BlackReveal;
    float FX_BackgroundR; float FX_BackgroundG; float FX_BackgroundB; float FX_BackgroundOpacity;
};
float4 bg_ps() : SV_TARGET
{
    return float4(saturate(FX_BackgroundR), saturate(FX_BackgroundG), saturate(FX_BackgroundB), saturate(FX_BackgroundOpacity));
}
)";

static HRESULT CompileShaderBlob(const char* source, const char* entryPoint,
    const char* target, ID3DBlob** outBlob)
{
    if (!source || !entryPoint || !target || !outBlob) return E_FAIL;
    *outBlob = nullptr;

    UINT flags = 0;
#ifdef _DEBUG
    flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif

    ID3DBlob* err = nullptr;
    HRESULT hr = D3DCompile(source, strlen(source), "VertexArt_Inline", nullptr,
        nullptr, entryPoint, target, flags, 0, outBlob, &err);
    if (FAILED(hr) && err)
        OutputDebugStringA((const char*)err->GetBufferPointer());
    SAFE_RELEASE(err);
    return hr;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) g_hModule = hModule;
    return TRUE;
}

CVertexShader::CVertexShader()
{
    pD3DDevice = nullptr; pD3DDeviceContext = nullptr; pD3DRenderTargetView = nullptr;
    pPixelShader = nullptr; pPSConstantBuffer = nullptr; pVertexShader = nullptr;
    pBlendState = nullptr; pOpaqueBlendState = nullptr; pNoDepthState = nullptr;
    pNoCullRasterizerState = nullptr; pPointSizeGS = nullptr; pBackgroundVS = nullptr; pBackgroundPS = nullptr;
    pCompositePS = nullptr;
    pAudioTexture = nullptr; pAudioSRV = nullptr; pAudioSampler = nullptr;
    pOffscreenTexture = nullptr; pOffscreenRTV = nullptr; pOffscreenSRV = nullptr;
    pHostCopyTexture = nullptr; pHostCopySRV = nullptr;

    ZeroMemory(m_SliderValue, sizeof(m_SliderValue));
    ZeroMemory(m_FX_param, sizeof(m_FX_param));
    ZeroMemory(&m_PSConstantBufferData, sizeof(m_PSConstantBufferData));

    m_DirectX_On = false; m_Width = m_Height = 0;
    m_ButtonLeft = m_ButtonRight = 0;
    m_BlackRevealSwitch = 0;
    m_FX_params_on = m_FX_Beats_on = 0;
    m_Time = 0; m_TimeInit = 0; m_ShaderIndex = 0;
    m_BlackAlpha = 1; m_DrawAlpha = 1; m_Zoom = 1; m_HueShift = 0;
    m_PointSize = 4.0f; m_TopologyDial = 0; m_VertexCountDialRaw = 1;
    m_AudioLevel = 0.0f; m_HasAudioSamples = false;
    m_BlackPixelsReveal = false;
    m_UseCustomBackground = 0;
    m_AudioTextureData.assign(AUDIO_TEX_WIDTH * AUDIO_TEX_HEIGHT, 0.0f);

    wsprintf(m_DllFolderPath, L""); wsprintf(m_DllFilename, L"");
}

CVertexShader::~CVertexShader() { Release_D3D11(); }

HRESULT VDJ_API CVertexShader::OnLoad()
{
    hInstance = g_hModule;
    Get_DllFolderPath_and_DllFilename();

    DeclareParameterSlider(&m_SliderValue[0], ID_SLIDER_1, "Shader", "Shdr", 0.0f);
    DeclareParameterSlider(&m_SliderValue[1], ID_SLIDER_2, "Background Opacity", "BgOp", 1.0f);
    DeclareParameterButton(&m_ButtonLeft, ID_BUTTON_1, "Shader-", "Shdr-");
    DeclareParameterButton(&m_ButtonRight, ID_BUTTON_2, "Shader+", "Shdr+");
    DeclareParameterSwitch(&m_BlackRevealSwitch, ID_SWITCH_3, "Black Reveal", "BlkRv", 0.0f);
    DeclareParameterSwitch(&m_FX_Beats_on, ID_SWITCH_1, "FX Beats", "FX_B", 0.0f);
    DeclareParameterSwitch(&m_FX_params_on, ID_SWITCH_2, "FX Params", "FX_P", 0.0f);
    DeclareParameterSlider(&m_SliderValue[2], ID_SLIDER_3, "Draw Opacity", "DrwOp", 1.0f);
    DeclareParameterSlider(&m_SliderValue[3], ID_SLIDER_4, "Zoom", "Zoom", 0.5f);
    DeclareParameterSlider(&m_SliderValue[4], ID_SLIDER_5, "Hue Shift", "Hue", 0.0f);
    DeclareParameterSlider(&m_SliderValue[5], ID_SLIDER_6, "Point Size", "PtSz", 0.15f);
    DeclareParameterSlider(&m_SliderValue[6], ID_SLIDER_7, "Topology", "Topo", 0.0f);
    DeclareParameterSlider(&m_SliderValue[7], ID_SLIDER_8, "Vertex Count", "VCnt", 1.0f);
    DeclareParameterSlider(&m_SliderValue[8], ID_SLIDER_9, "FX Param4", "FX_P4", 0.5f);
    DeclareParameterSlider(&m_SliderValue[9], ID_SLIDER_10, "FX Param5", "FX_P5", 0.5f);
    DeclareParameterSlider(&m_SliderValue[10], ID_SLIDER_11, "BG Red", "BGR", 1.0f);
    DeclareParameterSlider(&m_SliderValue[11], ID_SLIDER_12, "BG Green", "BGG", 1.0f);
    DeclareParameterSlider(&m_SliderValue[12], ID_SLIDER_13, "BG Blue", "BGB", 1.0f);
    DeclareParameterSlider(&m_SliderValue[13], ID_SLIDER_14, "BG Hue", "BGH", 0.0f);
    DeclareParameterSlider(&m_SliderValue[14], ID_SLIDER_15, "BG Sat", "BGS", 0.0f);
    DeclareParameterSlider(&m_SliderValue[15], ID_SLIDER_16, "BG Lum", "BGL", 1.0f);
    DeclareParameterSwitch(&m_UseCustomBackground, ID_SWITCH_4, "Custom Background", "BG_C", 0.0f);
    OnParameter(ID_INIT);
    SetBackgroundFromShaderDefault();
    return S_OK;
}

HRESULT VDJ_API CVertexShader::OnGetPluginInfo(TVdjPluginInfo8* info)
{
    info->Author = "locoDog";
    info->PluginName = "PixelShader8";
    info->Description = "Vertex-shader-driven generative overlay.";
    info->Flags = VDJFLAG_VIDEO_OVERLAY + 0x80;
    info->Version = "4.2.8";
    return S_OK;
}

ULONG VDJ_API CVertexShader::Release() { delete this; return 0; }

HRESULT VDJ_API CVertexShader::OnParameter(int id)
{
    if (id == ID_INIT)
    {
        for (int i = ID_SLIDER_1; i < ID_SLIDER_MAX; ++i) OnSlider(i);
        m_BlackPixelsReveal = (m_BlackRevealSwitch != 0);
        SetBackgroundFromShaderDefault();
    }
    else
    {
        OnButton(id);
        OnSlider(id);
        if (id == ID_SWITCH_3)
            m_BlackPixelsReveal = (m_BlackRevealSwitch != 0);
        if (id == ID_SWITCH_4 && !m_UseCustomBackground)
            SetBackgroundFromShaderDefault();
    }
    return S_OK;
}

void CVertexShader::OnButton(int id)
{
    float step = (NUMBER_VERTEXART_SHADERS <= 1) ? 0.0f :
        1.0f / float(NUMBER_VERTEXART_SHADERS - 1);

    if (id == ID_BUTTON_1 && m_ButtonLeft == 1)
    {
        m_SliderValue[0] = (m_SliderValue[0] - step < 0) ? 1.0f : m_SliderValue[0] - step;
        OnParameter(ID_SLIDER_1);
    }
    else if (id == ID_BUTTON_2 && m_ButtonRight == 1)
    {
        m_SliderValue[0] = (m_SliderValue[0] + step > 1) ? 0.0f : m_SliderValue[0] + step;
        OnParameter(ID_SLIDER_1);
    }
}

float CVertexShader::ParamAdjust(float value, float a, float b) { return a + value * (b - a); }

void CVertexShader::OnSlider(int id)
{
    switch (id)
    {
    case ID_SLIDER_1:
    {
        UINT n = (UINT)round(ParamAdjust(m_SliderValue[0], 0, float(NUMBER_VERTEXART_SHADERS - 1)));
        bool changed = n != m_ShaderIndex;
        m_ShaderIndex = n;
        if (!m_UseCustomBackground) SetBackgroundFromShaderDefault();
        if ((changed || !pVertexShader) && m_DirectX_On && pD3DDevice)
            Switch_VertexArtShader_D3D11(pD3DDevice, m_ShaderIndex);
        break;
    }
    case ID_SLIDER_2: m_BlackAlpha = m_SliderValue[1]; break;
    case ID_SLIDER_3: m_DrawAlpha = m_SliderValue[2]; break;
    case ID_SLIDER_4: m_Zoom = pow(10.0f, (m_SliderValue[3] - 0.5f) * 2.0f); break;
    case ID_SLIDER_5: m_HueShift = m_SliderValue[4]; break;
    case ID_SLIDER_6: m_PointSize = ParamAdjust(m_SliderValue[5], 1.0f, 32.0f); break;
    case ID_SLIDER_7: m_TopologyDial = (UINT)round(ParamAdjust(m_SliderValue[6], 0, float(NUMBER_TOPOLOGY_OPTIONS - 1))); break;
    case ID_SLIDER_8: m_VertexCountDialRaw = m_SliderValue[7]; break;
    case ID_SLIDER_9: m_FX_param[3] = m_SliderValue[8]; break;
    case ID_SLIDER_10: m_FX_param[4] = m_SliderValue[9]; break;
    case ID_SLIDER_11: SyncBackgroundFromRGB(); break;
    case ID_SLIDER_12: SyncBackgroundFromRGB(); break;
    case ID_SLIDER_13: SyncBackgroundFromRGB(); break;
    case ID_SLIDER_14: SyncBackgroundFromHSL(); break;
    case ID_SLIDER_15: SyncBackgroundFromHSL(); break;
    case ID_SLIDER_16: SyncBackgroundFromHSL(); break;
    }
}

HRESULT VDJ_API CVertexShader::OnGetParameterString(int id, char* out, int size)
{
    switch (id)
    {
    case ID_SLIDER_1: Display_Shader_Name(out, size); break;
    case ID_SLIDER_2: sprintf_s(out, size, "Background Opacity %.0f%%", m_BlackAlpha * 100.0f); break;
    case ID_SLIDER_3: sprintf_s(out, size, "%.0f%%", m_DrawAlpha * 100.0f); break;
    case ID_SLIDER_4: Display_Zoom(out, size); break;
    case ID_SLIDER_5: sprintf_s(out, size, "%.0f\xC2\xB0", m_HueShift * 360); break;
    case ID_SLIDER_6: sprintf_s(out, size, "%.0f px", m_PointSize); break;
    case ID_SLIDER_7: Display_Topology_Name(out, size); break;
    case ID_SLIDER_8: Display_VertexCount(out, size); break;
    case ID_SLIDER_9: Display_FX_Param4(out, size, m_FX_param[3]); break;
    case ID_SLIDER_10: Display_FX_Param5(out, size, m_FX_param[4]); break;
    case ID_SLIDER_11: Display_BackgroundRGB(out, size, 0); break;
    case ID_SLIDER_12: Display_BackgroundRGB(out, size, 1); break;
    case ID_SLIDER_13: Display_BackgroundRGB(out, size, 2); break;
    case ID_SLIDER_14: Display_BackgroundHSL(out, size, 0); break;
    case ID_SLIDER_15: Display_BackgroundHSL(out, size, 1); break;
    case ID_SLIDER_16: Display_BackgroundHSL(out, size, 2); break;
    }
    return S_OK;
}

HRESULT VDJ_API CVertexShader::OnDeviceInit()
{
    m_DirectX_On = true;
    m_Width = width; m_Height = height;
    HRESULT hr = GetDevice(VdjVideoEngineDirectX11, (void**)&pD3DDevice);
    if (hr != S_OK || !pD3DDevice) return E_FAIL;
    return Initialize_D3D11(pD3DDevice);
}

HRESULT VDJ_API CVertexShader::OnDeviceClose()
{
    Release_D3D11();
    SAFE_RELEASE(pD3DRenderTargetView);
    SAFE_RELEASE(pD3DDeviceContext);
    m_DirectX_On = false;
    return S_OK;
}

long long CVertexShader::GetCurrentTimeMilliseconds()
{
    auto now = std::chrono::system_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
}

void CVertexShader::setShaderPlaybackTime()
{
    m_Time = float(GetCurrentTimeMilliseconds() - m_TimeInit) / 1000.0f;
}

HRESULT VDJ_API CVertexShader::OnStart()
{
    m_TimeInit = GetCurrentTimeMilliseconds();
    return S_OK;
}

HRESULT VDJ_API CVertexShader::OnStop()
{
    m_Time = 0;
    m_TimeInit = 0;
    return S_OK;
}

HRESULT VDJ_API CVertexShader::OnDraw()
{
    setShaderPlaybackTime();
    if (m_Width != width || m_Height != height) OnResizeVideo();
    if (!pD3DDevice) return S_FALSE;

    pD3DDevice->GetImmediateContext(&pD3DDeviceContext);
    if (!pD3DDeviceContext) return S_FALSE;
    pD3DDeviceContext->OMGetRenderTargets(1, &pD3DRenderTargetView, nullptr);
    if (!pD3DRenderTargetView)
    {
        SAFE_RELEASE(pD3DDeviceContext);
        return S_FALSE;
    }

    HRESULT hr = Rendering_D3D11(pD3DDevice, pD3DDeviceContext, pD3DRenderTargetView);
    SAFE_RELEASE(pD3DRenderTargetView);
    SAFE_RELEASE(pD3DDeviceContext);
    return hr == S_OK ? S_OK : S_FALSE;
}

void CVertexShader::InitAudioLUT()
{
    const int fftN = 1024;
    const float twoPi = 6.28318530718f;

    m_CosLUT.assign(AUDIO_TEX_WIDTH, std::vector<float>(fftN, 0.0f));
    m_SinLUT.assign(AUDIO_TEX_WIDTH, std::vector<float>(fftN, 0.0f));

    for (UINT b = 0; b < AUDIO_TEX_WIDTH; ++b)
    {
        int k = (int)roundf(float(b) * float(fftN / 2 - 1) / float(std::max<UINT>(AUDIO_TEX_WIDTH - 1, 1)));
        if (k < 1) k = 1;
        if (k > fftN / 2 - 1) k = fftN / 2 - 1;

        for (int n = 0; n < fftN; ++n)
        {
            // Precompute Hann window combined with Sine / Cosine wave
            float w = 0.5f - 0.5f * cosf(twoPi * float(n) / float(fftN - 1));
            float a = twoPi * float(k * n) / float(fftN);

            m_CosLUT[b][n] = w * cosf(a);
            m_SinLUT[b][n] = w * sinf(a);
        }
    }

    m_AudioLUTInitialized = true;
}

HRESULT VDJ_API CVertexShader::OnAudioSamples(float* buffer, int nb)
{
    if (!buffer || nb <= 0) return S_OK;

    const int sampleCount = nb;

    // One-time generation of the Lookup Table
    if (!m_AudioLUTInitialized) {
        InitAudioLUT();
    }

    // 1. Accumulate incoming samples into ring buffer
    for (int i = 0; i < nb; ++i) {
        m_RingBuffer[m_RingBufferIndex] = buffer[i];
        m_RingBufferIndex = (m_RingBufferIndex + 1) % 2048;
    }

    if (m_PrevSpectrum.size() != AUDIO_TEX_WIDTH)
        m_PrevSpectrum.assign(AUDIO_TEX_WIDTH, 0.0f);

    std::vector<float> spectrum(AUDIO_TEX_WIDTH, 0.0f);
    const int fftN = 1024;
    const float minDb = -100.0f;
    const float maxDb = -30.0f;

    // Base offset for reading backwards from ring buffer
    const int startRingIdx = (m_RingBufferIndex - fftN + 2048) % 2048;

    for (UINT b = 0; b < AUDIO_TEX_WIDTH; ++b)
    {
        float re = 0.0f;
        float im = 0.0f;

        const float* cosPtr = m_CosLUT[b].data();
        const float* sinPtr = m_SinLUT[b].data();

        // FAST INNER LOOP: Zero trig calls! Pure vector-friendly math.
        for (int n = 0; n < fftN; ++n)
        {
            int ringIdx = (startRingIdx + n) % 2048;
            float sample = m_RingBuffer[ringIdx];

            re += sample * cosPtr[n];
            im -= sample * sinPtr[n];
        }

        float mag = sqrtf(re * re + im * im) * (2.0f / float(fftN));
        float db = 20.0f * log10f(std::max(mag, 1.0e-6f));
        float normalized = std::min(1.0f, std::max(0.0f, (db - minDb) / (maxDb - minDb)));

        // Exponential Moving Average (EMA) smoothing for visual stability
        float smoothed = m_PrevSpectrum[b] * 0.8f + normalized * 0.2f;
        m_PrevSpectrum[b] = smoothed;
        spectrum[b] = smoothed;
    }

    float rmsSum = 0.0f;
    float peak = 0.0f;

    for (int n = 0; n < sampleCount; ++n)
    {
        float v = fabsf(buffer[nb - sampleCount + n]);
        rmsSum += v * v;
        if (v > peak) peak = v;
    }

    float rms = sqrtf(
        rmsSum / float(sampleCount > 0 ? sampleCount : 1)
    );

    float level = sqrtf(rms) * 2.8f + peak * 0.25f;

    if (level > 1.0f) level = 1.0f;
    if (level < 0.0f) level = 0.0f;

    std::lock_guard<std::mutex> lock(m_AudioMutex);

    for (UINT y = AUDIO_TEX_HEIGHT - 1; y > 0; --y)
    {
        memcpy(
            &m_AudioTextureData[y * AUDIO_TEX_WIDTH],
            &m_AudioTextureData[(y - 1) * AUDIO_TEX_WIDTH],
            sizeof(float) * AUDIO_TEX_WIDTH
        );
    }

    memcpy(
        &m_AudioTextureData[0],
        spectrum.data(),
        sizeof(float) * AUDIO_TEX_WIDTH
    );

    m_HasAudioSamples = true;
    m_AudioLevel = m_AudioLevel * 0.75f + level * 0.25f;

    return S_OK;
}

void CVertexShader::OnResizeVideo() { m_Width = width; m_Height = height; }

EVertexArtTopology CVertexShader::Resolve_Topology()
{
    if (m_TopologyDial >= NUMBER_TOPOLOGY_OPTIONS - 1)
        return g_VertexArtShaders[m_ShaderIndex].DefaultTopology;
    return (EVertexArtTopology)m_TopologyDial;
}

UINT CVertexShader::Resolve_VertexCount()
{
    const float LOG_MAX = 0.95f;
    if (m_VertexCountDialRaw > 0.99f)
        return g_VertexArtShaders[m_ShaderIndex].DefaultVertexCount;

    if (m_VertexCountDialRaw >= LOG_MAX)
        return VERTEXCOUNT_MAX;

    const float lo = log10f((float)VERTEXCOUNT_MIN);
    const float hi = log10f((float)VERTEXCOUNT_MAX);
    float u = m_VertexCountDialRaw / LOG_MAX;
    UINT n = (UINT)roundf(powf(10.0f, lo + u * (hi - lo)));
    if (n < VERTEXCOUNT_MIN) n = VERTEXCOUNT_MIN;
    if (n > VERTEXCOUNT_MAX) n = VERTEXCOUNT_MAX;
    return n;
}

HRESULT CVertexShader::Initialize_D3D11(ID3D11Device* dev)
{
    ID3DBlob* b = nullptr;
    HRESULT hr = CompileShaderBlob(g_SharedPixelShaderSource, "ps_main", "ps_5_0", &b);
    if (FAILED(hr)) return hr;
    hr = dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &pPixelShader);
    SAFE_RELEASE(b);
    if (FAILED(hr)) return hr;

    hr = CompileShaderBlob(g_CompositePS_Source, "ps_composite", "ps_5_0", &b);
    if (FAILED(hr)) return hr;
    hr = dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &pCompositePS);
    SAFE_RELEASE(b);
    if (FAILED(hr)) return hr;

    if (FAILED(Switch_VertexArtShader_D3D11(dev, m_ShaderIndex))) return E_FAIL;
    if (FAILED(Create_PointSizeGeometryShader_D3D11(dev))) return E_FAIL;
    if (FAILED(Create_BackgroundShaders_D3D11(dev))) return E_FAIL;
    if (FAILED(Create_AudioTexture_D3D11(dev))) return E_FAIL;
    if (FAILED(Create_BlendState_D3D11(dev))) return E_FAIL;

    D3D11_DEPTH_STENCIL_DESC nd = {};
    nd.DepthEnable = FALSE;
    nd.StencilEnable = FALSE;
    if (FAILED(dev->CreateDepthStencilState(&nd, &pNoDepthState))) return E_FAIL;

    D3D11_RASTERIZER_DESC rd = {};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.FrontCounterClockwise = FALSE;
    rd.DepthClipEnable = TRUE;
    if (FAILED(dev->CreateRasterizerState(&rd, &pNoCullRasterizerState))) return E_FAIL;

    return Create_PSConstantBufferDynamic_D3D11(dev);
}

void CVertexShader::Release_D3D11()
{
    SAFE_RELEASE(pPixelShader);
    SAFE_RELEASE(pVertexShader);
    SAFE_RELEASE(pPSConstantBuffer);
    SAFE_RELEASE(pBlendState);
    SAFE_RELEASE(pOpaqueBlendState);
    SAFE_RELEASE(pNoDepthState);
    SAFE_RELEASE(pNoCullRasterizerState);
    SAFE_RELEASE(pPointSizeGS);
    SAFE_RELEASE(pBackgroundVS);
    SAFE_RELEASE(pBackgroundPS);
    SAFE_RELEASE(pCompositePS);
    SAFE_RELEASE(pAudioSRV);
    SAFE_RELEASE(pAudioTexture);
    SAFE_RELEASE(pAudioSampler);
    SAFE_RELEASE(pOffscreenTexture);
    SAFE_RELEASE(pOffscreenRTV);
    SAFE_RELEASE(pOffscreenSRV);
    SAFE_RELEASE(pHostCopyTexture);
    SAFE_RELEASE(pHostCopySRV);
}

HRESULT CVertexShader::EnsureOffscreenResources_D3D11(ID3D11Device* dev, ID3D11RenderTargetView* rtv)
{
    if (!dev || m_Width <= 0 || m_Height <= 0)
        return E_FAIL;

    DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM;
    if (rtv)
    {
        ID3D11Resource* res = nullptr;
        rtv->GetResource(&res);
        if (res)
        {
            ID3D11Texture2D* hostTex = nullptr;
            if (SUCCEEDED(res->QueryInterface(IID_PPV_ARGS(&hostTex))))
            {
                D3D11_TEXTURE2D_DESC htd;
                hostTex->GetDesc(&htd);
                format = htd.Format;
                hostTex->Release();
            }
            res->Release();
        }
    }

    D3D11_TEXTURE2D_DESC td = {};
    if (pOffscreenTexture)
        pOffscreenTexture->GetDesc(&td);

    if (pOffscreenTexture &&
        td.Width == (UINT)m_Width &&
        td.Height == (UINT)m_Height &&
        td.Format == format)
        return S_OK;

    SAFE_RELEASE(pOffscreenTexture);
    SAFE_RELEASE(pOffscreenRTV);
    SAFE_RELEASE(pOffscreenSRV);
    SAFE_RELEASE(pHostCopyTexture);
    SAFE_RELEASE(pHostCopySRV);

    td = {};
    td.Width = (UINT)m_Width;
    td.Height = (UINT)m_Height;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = format;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    HRESULT hr = dev->CreateTexture2D(&td, nullptr, &pOffscreenTexture);
    if (FAILED(hr)) return hr;

    hr = dev->CreateRenderTargetView(pOffscreenTexture, nullptr, &pOffscreenRTV);
    if (FAILED(hr)) return hr;

    hr = dev->CreateShaderResourceView(pOffscreenTexture, nullptr, &pOffscreenSRV);
    if (FAILED(hr)) return hr;

    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    hr = dev->CreateTexture2D(&td, nullptr, &pHostCopyTexture);
    if (FAILED(hr)) return hr;

    hr = dev->CreateShaderResourceView(pHostCopyTexture, nullptr, &pHostCopySRV);
    if (FAILED(hr)) return hr;

    return S_OK;
}

HRESULT CVertexShader::Rendering_D3D11(ID3D11Device* dev,ID3D11DeviceContext* ctx,ID3D11RenderTargetView* rtv)
{
    if (!dev || !ctx || !rtv || !pVertexShader || !pPixelShader)
        return S_FALSE;

    if (FAILED(EnsureOffscreenResources_D3D11(dev, rtv)))
        return S_FALSE;

    Update_AudioTexture_D3D11(ctx);

    EVertexArtTopology topo = Resolve_Topology();
    UINT count = Resolve_VertexCount();
    D3D11_PRIMITIVE_TOPOLOGY d3dTopo = D3D11_PRIMITIVE_TOPOLOGY_POINTLIST;
    UINT drawCount = count;
    bool pointGS = false;

    switch (topo)
    {
    case VERTEXART_TOPOLOGY_POINTS:
        d3dTopo = D3D11_PRIMITIVE_TOPOLOGY_POINTLIST;
        pointGS = (pPointSizeGS && m_PointSize > 0);
        break;
    case VERTEXART_TOPOLOGY_LINE:
        d3dTopo = D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
        drawCount = (count / 2) * 2;
        break;
    case VERTEXART_TOPOLOGY_LINE_STRIP:
        d3dTopo = D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
        break;
    case VERTEXART_TOPOLOGY_LINE_LOOP:
        d3dTopo = D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
        drawCount = (count >= 2) ? count + 1 : count;
        break;
    case VERTEXART_TOPOLOGY_TRI_STRIP:
        d3dTopo = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
        break;
    case VERTEXART_TOPOLOGY_TRI_FAN:
        d3dTopo = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        drawCount = (count >= 3) ? (count - 2) * 3 : 0;
        break;
    case VERTEXART_TOPOLOGY_TRIANGLE:
        d3dTopo = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        drawCount = (count / 3) * 3;
        break;
    default:
        break;
    }

    m_PSConstantBufferData.FX_VertexCount = (float)count;
    m_PSConstantBufferData.FX_TopologyMode = (float)topo;
    if (FAILED(Update_PSConstantBufferDynamic_D3D11(ctx)))
        return S_FALSE;

    // Save host pipeline state
    ID3D11VertexShader* oldVS = nullptr;
    ID3D11PixelShader* oldPS = nullptr;
    ID3D11GeometryShader* oldGS = nullptr;
    ID3D11InputLayout* oldIL = nullptr;
    ID3D11Buffer* oldVB = nullptr;
    ID3D11Buffer* oldVSCB = nullptr;
    ID3D11Buffer* oldPSCB = nullptr;
    ID3D11Buffer* oldGSCB = nullptr;
    ID3D11ShaderResourceView* oldVSSRV = nullptr;
    ID3D11SamplerState* oldVSSampler = nullptr;
    ID3D11ShaderResourceView* oldPSSRV[2] = { nullptr, nullptr };
    ID3D11BlendState* oldBlend = nullptr;
    ID3D11RasterizerState* oldRasterizer = nullptr;
    ID3D11DepthStencilState* oldDepth = nullptr;
    ID3D11DepthStencilView* oldDSV = nullptr;
    ID3D11RenderTargetView* oldRTV = nullptr;
    UINT oldStencilRef = 0;
    UINT stride = 0, offset = 0;
    FLOAT blendFactor[4] = { 0,0,0,0 };
    UINT sampleMask = 0xffffffff;
    D3D11_PRIMITIVE_TOPOLOGY oldTopo = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;

    ctx->OMGetRenderTargets(1, &oldRTV, &oldDSV);
    ctx->VSGetShader(&oldVS, nullptr, nullptr);
    ctx->PSGetShader(&oldPS, nullptr, nullptr);
    ctx->GSGetShader(&oldGS, nullptr, nullptr);
    ctx->IAGetInputLayout(&oldIL);
    ctx->IAGetPrimitiveTopology(&oldTopo);
    ctx->IAGetVertexBuffers(0, 1, &oldVB, &stride, &offset);
    ctx->VSGetConstantBuffers(0, 1, &oldVSCB);
    ctx->PSGetConstantBuffers(0, 1, &oldPSCB);
    ctx->GSGetConstantBuffers(0, 1, &oldGSCB);
    ctx->VSGetShaderResources(0, 1, &oldVSSRV);
    ctx->VSGetSamplers(0, 1, &oldVSSampler);
    ctx->PSGetShaderResources(0, 2, oldPSSRV);
    ctx->OMGetBlendState(&oldBlend, blendFactor, &sampleMask);
    ctx->RSGetState(&oldRasterizer);
    ctx->OMGetDepthStencilState(&oldDepth, &oldStencilRef);

    ctx->RSSetState(pNoCullRasterizerState);
    ctx->OMSetDepthStencilState(pNoDepthState, 0);
    ctx->IASetInputLayout(nullptr);

    ID3D11Buffer* nullVB = nullptr;
    UINT zero = 0;
    ctx->IASetVertexBuffers(0, 1, &nullVB, &zero, &zero);
    ctx->VSSetConstantBuffers(0, 1, &pPSConstantBuffer);
    ctx->PSSetConstantBuffers(0, 1, &pPSConstantBuffer);
    ctx->GSSetConstantBuffers(0, 1, &pPSConstantBuffer);
    ctx->VSSetShaderResources(0, 1, &pAudioSRV);
    ctx->VSSetSamplers(0, 1, &pAudioSampler);

    // --- OFFSCREEN PASS & COMPOSITING ---

    // 1. Snapshot host backbuffer
    ID3D11Resource* hostResource = nullptr;
    rtv->GetResource(&hostResource);
    if (hostResource)
    {
        //if(m_BlackPixelsReveal)
            ctx->CopyResource(pHostCopyTexture, hostResource);
        hostResource->Release();
    }

    // 2. Render background quad & vertex art shader into offscreen target
    FLOAT clearZero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    ctx->ClearRenderTargetView(pOffscreenRTV, clearZero);
    ctx->OMSetRenderTargets(1, &pOffscreenRTV, nullptr);

    // Render Background quad into offscreen target
    if (pBackgroundVS && pBackgroundPS && m_BlackAlpha > 0.0f)
    {
        FLOAT zeroBlend[4] = { 0,0,0,0 };
        ctx->OMSetBlendState(pOpaqueBlendState, zeroBlend, 0xffffffff);
        ctx->GSSetShader(nullptr, nullptr, 0);
        ctx->VSSetShader(pBackgroundVS, nullptr, 0);
        ctx->PSSetShader(pBackgroundPS, nullptr, 0);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        ctx->Draw(4, 0);
    }

    // Render Vertex Art Shader into offscreen target
    if (drawCount)
    {
        ctx->OMSetBlendState(pBlendState, blendFactor, sampleMask);
        ctx->VSSetShader(pVertexShader, nullptr, 0);
        ctx->PSSetShader(pPixelShader, nullptr, 0);
        ctx->GSSetShader(pointGS ? pPointSizeGS : nullptr, nullptr, 0);
        ctx->IASetPrimitiveTopology(d3dTopo);
        ctx->Draw(drawCount, 0);
    }

    // 3. Composite pass back to host backbuffer
    ctx->OMSetRenderTargets(1, &rtv, nullptr);
    ctx->OMSetBlendState(pOpaqueBlendState, blendFactor, sampleMask);

    ID3D11ShaderResourceView* compSRVs[2] = { pOffscreenSRV, pHostCopySRV };
    ctx->PSSetShaderResources(0, 2, compSRVs);

    ctx->GSSetShader(nullptr, nullptr, 0);
    ctx->VSSetShader(pBackgroundVS, nullptr, 0);
    ctx->PSSetShader(pCompositePS, nullptr, 0);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->Draw(4, 0);

    // Unbind composite SRVs from PS slots
    ID3D11ShaderResourceView* nullSRVs[2] = { nullptr, nullptr };
    ctx->PSSetShaderResources(0, 2, nullSRVs);

    // Restore host pipeline state
    ctx->OMSetRenderTargets(1, &oldRTV, oldDSV);
    ctx->OMSetBlendState(oldBlend, blendFactor, sampleMask);
    ctx->OMSetDepthStencilState(oldDepth, oldStencilRef);
    ctx->RSSetState(oldRasterizer);
    ctx->VSSetShader(oldVS, nullptr, 0);
    ctx->PSSetShader(oldPS, nullptr, 0);
    ctx->GSSetShader(oldGS, nullptr, 0);
    ctx->IASetInputLayout(oldIL);
    ctx->IASetPrimitiveTopology(oldTopo);
    ctx->IASetVertexBuffers(0, 1, &oldVB, &stride, &offset);
    ctx->VSSetConstantBuffers(0, 1, &oldVSCB);
    ctx->PSSetConstantBuffers(0, 1, &oldPSCB);
    ctx->GSSetConstantBuffers(0, 1, &oldGSCB);
    ctx->VSSetShaderResources(0, 1, &oldVSSRV);
    ctx->VSSetSamplers(0, 1, &oldVSSampler);
    ctx->PSSetShaderResources(0, 2, oldPSSRV);

    SAFE_RELEASE(oldVS); SAFE_RELEASE(oldPS); SAFE_RELEASE(oldGS);
    SAFE_RELEASE(oldIL); SAFE_RELEASE(oldVB);
    SAFE_RELEASE(oldVSCB); SAFE_RELEASE(oldPSCB); SAFE_RELEASE(oldGSCB);
    SAFE_RELEASE(oldVSSRV); SAFE_RELEASE(oldVSSampler);
    SAFE_RELEASE(oldPSSRV[0]); SAFE_RELEASE(oldPSSRV[1]);
    SAFE_RELEASE(oldBlend); SAFE_RELEASE(oldRasterizer);
    SAFE_RELEASE(oldDepth); SAFE_RELEASE(oldDSV); SAFE_RELEASE(oldRTV);

    return S_OK;
}

HRESULT CVertexShader::Switch_VertexArtShader_D3D11(ID3D11Device* dev, UINT idx)
{
    if (!dev || idx >= NUMBER_VERTEXART_SHADERS) return E_FAIL;
    std::string src = std::string(g_CommonPreamble) + g_VertexArtShaders[idx].PositionColorSource;
    ID3DBlob* b = nullptr;
    HRESULT hr = CompileShaderBlob(src.c_str(), "vs_main", "vs_5_0", &b);
    if (FAILED(hr)) return hr;
    ID3D11VertexShader* vs = nullptr;
    hr = dev->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &vs);
    SAFE_RELEASE(b);
    if (FAILED(hr)) return hr;
    SAFE_RELEASE(pVertexShader);
    pVertexShader = vs;
    return S_OK;
}

HRESULT CVertexShader::Create_PointSizeGeometryShader_D3D11(ID3D11Device* dev)
{
    ID3DBlob* b = nullptr;
    HRESULT hr = CompileShaderBlob(g_PointSizeGS_Source, "gs_main", "gs_5_0", &b);
    if (FAILED(hr)) return hr;
    hr = dev->CreateGeometryShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &pPointSizeGS);
    SAFE_RELEASE(b);
    return hr;
}

HRESULT CVertexShader::Create_AudioTexture_D3D11(ID3D11Device* dev)
{
    if (!dev) return E_FAIL;

    D3D11_TEXTURE2D_DESC td = {};
    td.Width = AUDIO_TEX_WIDTH;
    td.Height = AUDIO_TEX_HEIGHT;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R32_FLOAT;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DYNAMIC;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    HRESULT hr = dev->CreateTexture2D(&td, nullptr, &pAudioTexture);
    if (FAILED(hr)) return hr;

    D3D11_SHADER_RESOURCE_VIEW_DESC sd = {};
    sd.Format = td.Format;
    sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    sd.Texture2D.MipLevels = 1;
    hr = dev->CreateShaderResourceView(pAudioTexture, &sd, &pAudioSRV);
    if (FAILED(hr)) return hr;

    D3D11_SAMPLER_DESC samp = {};
    samp.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    samp.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.ComparisonFunc = D3D11_COMPARISON_NEVER;
    samp.MinLOD = 0;
    samp.MaxLOD = D3D11_FLOAT32_MAX;
    return dev->CreateSamplerState(&samp, &pAudioSampler);
}

HRESULT CVertexShader::Update_AudioTexture_D3D11(ID3D11DeviceContext* ctx)
{
    if (!ctx || !pAudioTexture) return E_FAIL;

    std::vector<float> copy;
    {
        std::lock_guard<std::mutex> lock(m_AudioMutex);
        copy = m_AudioTextureData;
    }

    D3D11_MAPPED_SUBRESOURCE mapped = {};
    HRESULT hr = ctx->Map(pAudioTexture, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped);
    if (FAILED(hr)) return hr;

    for (UINT y = 0; y < AUDIO_TEX_HEIGHT; ++y)
    {
        memcpy((BYTE*)mapped.pData + y * mapped.RowPitch,
            &copy[y * AUDIO_TEX_WIDTH],
            sizeof(float) * AUDIO_TEX_WIDTH);
    }

    ctx->Unmap(pAudioTexture, 0);
    return S_OK;
}

HRESULT CVertexShader::Create_BackgroundShaders_D3D11(ID3D11Device* dev)
{
    ID3DBlob* b = nullptr;
    HRESULT hr = CompileShaderBlob(g_BackgroundVS_Source, "bg_vs", "vs_5_0", &b);
    if (FAILED(hr)) return hr;
    hr = dev->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &pBackgroundVS);
    SAFE_RELEASE(b);
    if (FAILED(hr)) return hr;
    hr = CompileShaderBlob(g_BackgroundPS_Source, "bg_ps", "ps_5_0", &b);
    if (FAILED(hr)) return hr;
    hr = dev->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &pBackgroundPS);
    SAFE_RELEASE(b);
    return hr;
}

HRESULT CVertexShader::Create_BlendState_D3D11(ID3D11Device* dev)
{
    D3D11_BLEND_DESC d = {};
    d.RenderTarget[0].BlendEnable = TRUE;
    d.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    d.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    d.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    d.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    d.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    d.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    d.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    HRESULT hr = dev->CreateBlendState(&d, &pBlendState);
    if (FAILED(hr)) return hr;

    d = {};
    d.RenderTarget[0].BlendEnable = FALSE;
    d.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    return dev->CreateBlendState(&d, &pOpaqueBlendState);
}

HRESULT CVertexShader::Create_PSConstantBufferDynamic_D3D11(ID3D11Device* dev)
{
    UINT bytes = (sizeof(PS_CONSTANTBUFFER) + 15) & ~15u;
    D3D11_BUFFER_DESC d = {};
    d.Usage = D3D11_USAGE_DYNAMIC;
    d.ByteWidth = bytes;
    d.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    return dev->CreateBuffer(&d, nullptr, &pPSConstantBuffer);
}

HRESULT CVertexShader::Update_PSConstantBufferDynamic_D3D11(ID3D11DeviceContext* ctx)
{
    if (FAILED(Update_PSConstantBufferData_D3D11()) || !pPSConstantBuffer) return E_FAIL;
    D3D11_MAPPED_SUBRESOURCE m = {};
    HRESULT hr = ctx->Map(pPSConstantBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &m);
    if (FAILED(hr)) return hr;
    memcpy(m.pData, &m_PSConstantBufferData, sizeof(PS_CONSTANTBUFFER));
    ctx->Unmap(pPSConstantBuffer, 0);
    return S_OK;
}

HRESULT CVertexShader::Update_PSConstantBufferData_D3D11()
{
    m_PSConstantBufferData.FX_Time = m_Time;
    m_PSConstantBufferData.FX_SongPosBeats = (SongPosBeats < 0) ? 0.0f : (float)SongPosBeats;
    m_PSConstantBufferData.FX_Width = (float)m_Width;
    m_PSConstantBufferData.FX_Height = (float)m_Height;
    m_PSConstantBufferData.FX_Beats_on = (float)m_FX_Beats_on;
    m_PSConstantBufferData.FX_params_on = (float)m_FX_params_on;
    m_PSConstantBufferData.FX_param1 = m_FX_param[0];
    m_PSConstantBufferData.FX_param2 = m_FX_param[1];
    m_PSConstantBufferData.FX_param3 = m_FX_param[2];
    m_PSConstantBufferData.FX_param4 = m_FX_param[3];
    m_PSConstantBufferData.FX_param5 = m_FX_param[4];
    m_PSConstantBufferData.FX_BlackAlpha = m_BlackAlpha;
    m_PSConstantBufferData.FX_DrawAlpha = m_DrawAlpha;
    m_PSConstantBufferData.FX_Zoom = m_Zoom;
    m_PSConstantBufferData.FX_HueShift = m_HueShift;
    m_PSConstantBufferData.FX_PointSize = m_PointSize;
    m_PSConstantBufferData.FX_AudioLevel = m_HasAudioSamples ? m_AudioLevel : 1.0f;
    m_PSConstantBufferData.FX_BlackReveal = m_BlackPixelsReveal ? 1.0f : 0.0f;
    m_PSConstantBufferData.FX_BackgroundR = m_SliderValue[10];
    m_PSConstantBufferData.FX_BackgroundG = m_SliderValue[11];
    m_PSConstantBufferData.FX_BackgroundB = m_SliderValue[12];
    m_PSConstantBufferData.FX_BackgroundOpacity = m_BlackAlpha;
    return S_OK;
}

bool CVertexShader::Get_DllFolderPath_and_DllFilename()
{
    if (!hInstance) return false;
    WCHAR path[2048] = {};
    DWORD len = GetModuleFileName(hInstance, path, (DWORD)std::size(path));
    if (!len || len == std::size(path)) return false;
    WCHAR* p = wcsrchr(path, L'\\');
    if (!p) return false;
    size_t folder = (p - path) + 1;
    wcsncpy_s(m_DllFolderPath, std::size(m_DllFolderPath), path, folder);
    wcscpy_s(m_DllFilename, std::size(m_DllFilename), p + 1);
    WCHAR* ext = wcsrchr(m_DllFilename, L'.');
    if (ext) *ext = 0;
    return true;
}

static float VA_Hue2RGB(float p, float q, float t)
{
    if (t < 0) t += 1; if (t > 1) t -= 1;
    if (t < 1.0f / 6.0f) return p + (q - p) * 6.0f * t;
    if (t < 1.0f / 2.0f) return q;
    if (t < 2.0f / 3.0f) return p + (q - p) * (2.0f / 3.0f - t) * 6.0f;
    return p;
}

void CVertexShader::RGBToHSL(float r, float g, float b, float& h, float& s, float& l)
{
    float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b)); l = (mx + mn) * 0.5f;
    if (mx == mn) { h = 0; s = 0; return; }
    float d = mx - mn; s = (l > 0.5f) ? d / (2.0f - mx - mn) : d / (mx + mn);
    if (mx == r) h = (g - b) / d + (g < b ? 6.0f : 0.0f); else if (mx == g) h = (b - r) / d + 2.0f; else h = (r - g) / d + 4.0f;
    h /= 6.0f;
}

void CVertexShader::HSLToRGB(float h, float s, float l, float& r, float& g, float& b)
{
    if (s <= 0.00001f) { r = g = b = l; return; }
    float q = l < 0.5f ? l * (1 + s) : l + s - l * s; float p = 2 * l - q;
    r = VA_Hue2RGB(p, q, h + 1.0f / 3.0f); g = VA_Hue2RGB(p, q, h); b = VA_Hue2RGB(p, q, h - 1.0f / 3.0f);
}

void CVertexShader::SetBackgroundFromShaderDefault()
{
    if (m_ShaderIndex >= NUMBER_VERTEXART_SHADERS)return;
    const auto& d = g_VertexArtShaders[m_ShaderIndex];
    m_SliderValue[10] = d.DefaultBackgroundR / 255.0f; m_SliderValue[11] = d.DefaultBackgroundG / 255.0f; m_SliderValue[12] = d.DefaultBackgroundB / 255.0f;
    m_SliderValue[13] = d.DefaultBackgroundH / 239.0f; m_SliderValue[14] = d.DefaultBackgroundS / 240.0f; m_SliderValue[15] = d.DefaultBackgroundL / 240.0f;
}
void CVertexShader::SyncBackgroundFromRGB() { float h, s, l; RGBToHSL(m_SliderValue[10], m_SliderValue[11], m_SliderValue[12], h, s, l); m_SliderValue[13] = h; m_SliderValue[14] = s; m_SliderValue[15] = l; }
void CVertexShader::SyncBackgroundFromHSL() { float r, g, b; HSLToRGB(m_SliderValue[13], m_SliderValue[14], m_SliderValue[15], r, g, b); m_SliderValue[10] = r; m_SliderValue[11] = g; m_SliderValue[12] = b; }
void CVertexShader::Display_BackgroundRGB(char* out, int size, int c) { const char* n = c == 0 ? "R" : (c == 1 ? "G" : "B"); sprintf_s(out, size, "%s %.0f", n, m_SliderValue[10 + c] * 255.0f); }
void CVertexShader::Display_BackgroundHSL(char* out, int size, int c) { const char* n = c == 0 ? "H" : (c == 1 ? "S" : "L"); float v = c == 0 ? m_SliderValue[13] * 239.0f : (c == 1 ? m_SliderValue[14] * 240.0f : m_SliderValue[15] * 240.0f); sprintf_s(out, size, "%s %.0f", n, v); }

void CVertexShader::Display_Shader_Name(char* out, int size)
{
    if (m_ShaderIndex >= NUMBER_VERTEXART_SHADERS) { sprintf_s(out, size, "Shader error"); return; }
    WideCharToMultiByte(CP_UTF8, 0, g_VertexArtShaders[m_ShaderIndex].Name, -1, out, size, nullptr, nullptr);
}

void CVertexShader::Display_Topology_Name(char* out, int size)
{
    if (m_TopologyDial >= NUMBER_TOPOLOGY_OPTIONS) { sprintf_s(out, size, "Topology error"); return; }
    WideCharToMultiByte(CP_UTF8, 0, m_TopologyOptionList[m_TopologyDial], -1, out, size, nullptr, nullptr);
}

void CVertexShader::Display_VertexCount(char* out, int size)
{
    if (m_VertexCountDialRaw > 0.99f)
        sprintf_s(out, size, "Shader Default (%u)", g_VertexArtShaders[m_ShaderIndex].DefaultVertexCount);
    else
        sprintf_s(out, size, "%u", Resolve_VertexCount());
}

void CVertexShader::Display_Zoom(char* out, int size) { sprintf_s(out, size, "%.2fx", m_Zoom); }
void CVertexShader::Display_FX_Param4(char* out, int size, float v) { sprintf_s(out, size, "%.2f (Param4)", v); }
void CVertexShader::Display_FX_Param5(char* out, int size, float v) { sprintf_s(out, size, "%.2f (Param5)", v); }