#ifndef VERTEXSHADER_H
#define VERTEXSHADER_H
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "vdjVideo8.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <chrono>
#include <cmath>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <vector>
#include <mutex>
#include "VertexArt.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

class CVertexShader : public IVdjPluginVideoFx8
{
public:
    CVertexShader();
    ~CVertexShader();
    HRESULT VDJ_API OnLoad();
    HRESULT VDJ_API OnGetPluginInfo(TVdjPluginInfo8* info);
    ULONG   VDJ_API Release();
    HRESULT VDJ_API OnParameter(int id);
    HRESULT VDJ_API OnGetParameterString(int id, char* outParam, int outParamSize);
    HRESULT VDJ_API OnDeviceInit();
    HRESULT VDJ_API OnDeviceClose();
    HRESULT VDJ_API OnDraw();
    HRESULT VDJ_API OnStart();
    HRESULT VDJ_API OnStop();
    HRESULT VDJ_API OnAudioSamples(float* buffer, int nb);

private:
    static const UINT SLIDERVALUE_COUNT = 16;
    static const UINT FX_PARAM_COUNT = 5;
    static const UINT VERTEXCOUNT_MAX = 100000;
    static const UINT VERTEXCOUNT_MIN = 3;
    static const UINT AUDIO_TEX_WIDTH = 128;
    static const UINT AUDIO_TEX_HEIGHT = 64;

    static const UINT NUMBER_TOPOLOGY_OPTIONS = 8;
    const WCHAR* m_TopologyOptionList[NUMBER_TOPOLOGY_OPTIONS] = {
        L"Tri Fan", L"Tri Strip", L"Line Loop", L"Line Strip",
       L"Line", L"Points", L"Triangle", L"Shader Default"
    };

    __declspec(align(16)) struct PS_CONSTANTBUFFER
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
        float FX_BlackAlpha;   // opacity for shader-declared background pixels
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

    void OnResizeVideo();
    void OnButton(int id);
    float ParamAdjust(float value, float ValMin, float ValMax);
    void OnSlider(int id);
    bool Get_DllFolderPath_and_DllFilename();
    void Display_Shader_Name(char* outParam, int outParamSize);
    void Display_Topology_Name(char* outParam, int outParamSize);
    void Display_VertexCount(char* outParam, int outParamSize);
    void Display_Zoom(char* outParam, int outParamSize);
    void Display_FX_Param4(char* outParam, int outParamSize, float value);
    void Display_FX_Param5(char* outParam, int outParamSize, float value);
    void Display_BackgroundRGB(char* outParam, int outParamSize, int channel);
    void Display_BackgroundHSL(char* outParam, int outParamSize, int channel);
    void SetBackgroundFromShaderDefault();
    void SyncBackgroundFromRGB();
    void SyncBackgroundFromHSL();
    void RGBToHSL(float r, float g, float b, float& h, float& s, float& l);
    void HSLToRGB(float h, float s, float l, float& r, float& g, float& b);
    long long GetCurrentTimeMilliseconds();
    void setShaderPlaybackTime();


    EVertexArtTopology Resolve_Topology();
    UINT Resolve_VertexCount();

    HRESULT Initialize_D3D11(ID3D11Device* pDevice);
    void Release_D3D11();
    HRESULT Rendering_D3D11(ID3D11Device* pDevice, ID3D11DeviceContext* pDeviceContext, ID3D11RenderTargetView* pRenderTargetView);
    HRESULT Switch_VertexArtShader_D3D11(ID3D11Device* pDevice, UINT shaderIndex);
    HRESULT Create_PointSizeGeometryShader_D3D11(ID3D11Device* pDevice);
    HRESULT Create_AudioTexture_D3D11(ID3D11Device* pDevice);
    HRESULT Update_AudioTexture_D3D11(ID3D11DeviceContext* ctx);
    HRESULT Create_BackgroundShaders_D3D11(ID3D11Device* pDevice);
    HRESULT Create_BlendState_D3D11(ID3D11Device* pDevice);
    HRESULT Create_PSConstantBufferDynamic_D3D11(ID3D11Device* pDevice);
    HRESULT Update_PSConstantBufferDynamic_D3D11(ID3D11DeviceContext* ctx);
    HRESULT Update_PSConstantBufferData_D3D11();
    HRESULT EnsureOffscreenResources_D3D11(ID3D11Device* pDevice, ID3D11RenderTargetView* pRTV);

    ID3D11Device* pD3DDevice;
    ID3D11DeviceContext* pD3DDeviceContext;
    ID3D11RenderTargetView* pD3DRenderTargetView;
    ID3D11PixelShader* pPixelShader;
    ID3D11Buffer* pPSConstantBuffer;
    PS_CONSTANTBUFFER m_PSConstantBufferData;
    ID3D11VertexShader* pVertexShader;
    ID3D11BlendState* pBlendState;
    ID3D11BlendState* pOpaqueBlendState;
    ID3D11DepthStencilState* pNoDepthState;
    ID3D11RasterizerState* pNoCullRasterizerState;
    ID3D11GeometryShader* pPointSizeGS;
    ID3D11VertexShader* pBackgroundVS;
    ID3D11PixelShader* pBackgroundPS;
    ID3D11PixelShader* pCompositePS;
    ID3D11Texture2D* pAudioTexture;
    ID3D11ShaderResourceView* pAudioSRV;
    ID3D11SamplerState* pAudioSampler;

    // Two-pass Black Reveal offscreen resources
    ID3D11Texture2D* pOffscreenTexture;
    ID3D11RenderTargetView* pOffscreenRTV;
    ID3D11ShaderResourceView* pOffscreenSRV;
    ID3D11Texture2D* pHostCopyTexture;
    ID3D11ShaderResourceView* pHostCopySRV;

    WCHAR m_DllFolderPath[2000];
    WCHAR m_DllFilename[50];
    bool m_DirectX_On;
    int m_Width;
    int m_Height;
    long long m_TimeInit;
    float m_Time;
    float m_SliderValue[SLIDERVALUE_COUNT];
    int m_FX_Beats_on;
    int m_FX_params_on;
    float m_FX_param[FX_PARAM_COUNT];
    int m_ButtonLeft;
    int m_ButtonRight;

    UINT m_ShaderIndex;
    float m_BlackAlpha;
    float m_DrawAlpha;
    float m_Zoom;
    float m_HueShift;
    float m_PointSize;
    UINT m_TopologyDial;
    float m_VertexCountDialRaw;
    float m_AudioLevel;
    bool m_HasAudioSamples;
    bool m_BlackPixelsReveal;
    std::vector<float> m_AudioTextureData;
    std::mutex m_AudioMutex;
    int m_BlackRevealSwitch;
    int m_UseCustomBackground;
    std::vector<float> m_PrevSpectrum;
    float m_RingBuffer[2048] = { 0.0f };
    int m_RingBufferIndex = 0;

    bool m_AudioLUTInitialized = false;
    std::vector<std::vector<float>> m_CosLUT;
    std::vector<std::vector<float>> m_SinLUT;

    void InitAudioLUT();

    typedef enum _ID_Interface
    {
        ID_INIT,
        ID_SLIDER_1, ID_SLIDER_2, ID_SLIDER_3, ID_SLIDER_4, ID_SLIDER_5,
        ID_SLIDER_6, ID_SLIDER_7, ID_SLIDER_8, ID_SLIDER_9, ID_SLIDER_10,
        ID_SLIDER_11, ID_SLIDER_12, ID_SLIDER_13, ID_SLIDER_14, ID_SLIDER_15, ID_SLIDER_16,
        ID_SLIDER_MAX,
        ID_SWITCH_1, ID_SWITCH_2, ID_SWITCH_3, ID_SWITCH_4,
        ID_BUTTON_1, ID_BUTTON_2,
    } ID_Interface;

#ifndef SAFE_RELEASE
#define SAFE_RELEASE(x) { if ((x)!=nullptr) { (x)->Release(); (x)=nullptr; } }
#endif
};

#endif