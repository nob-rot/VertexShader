#ifndef VERTEXART_H
#define VERTEXART_H

enum EVertexArtTopology
{
    VERTEXART_TOPOLOGY_TRI_FAN = 0,
    VERTEXART_TOPOLOGY_TRI_STRIP = 1,
    VERTEXART_TOPOLOGY_LINE_LOOP = 2,
    VERTEXART_TOPOLOGY_LINE_STRIP = 3,
    VERTEXART_TOPOLOGY_LINE = 4,
    VERTEXART_TOPOLOGY_POINTS = 5,
    VERTEXART_TOPOLOGY_TRIANGLE = 6,
};

struct VertexArtShaderDef
{
    const wchar_t* Name;
    const char* PositionColorSource;
    EVertexArtTopology DefaultTopology;
    UINT DefaultVertexCount;
    unsigned DefaultBackgroundR, DefaultBackgroundG, DefaultBackgroundB;
    unsigned DefaultBackgroundH, DefaultBackgroundS, DefaultBackgroundL;
};



/*
Style guide for LLM authors

separate declarations rather than compact comma declarations;
ordinary if / else blocks favoured over deeply nested ternaries;
explicit 0.0f / 1.0f floating-point constants;
straightforward float2 construction;
avoid unnecessarily clever expressions in GetPosition().

remember to fix for aspect ratio
shaders that contain "POC" in the name are Proof Of Concept 

*/



static const char* g_VertexArt_Spiral_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	float u = (float)logicalIndex / max(vertexCount, 1.0f);
	float turns = (FX_params_on > 0.5f) ? lerp(1.0f, 20.0f, FX_param4) : 8.0f;
	float speed = (FX_params_on > 0.5f) ? lerp(0.0f, 4.0f, FX_param5) : 0.5f;
	float angle = u * 6.2831853f * turns + t * speed;
	float radius = u * 0.9f;
	float aspect = FX_Height / max(FX_Width, 1.0f);
	return float4(cos(angle) * radius, sin(angle) * radius * aspect, 0, 1);
}
float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	float u = (float)logicalIndex / max(vertexCount, 1.0f);
	float hueSpd = (FX_params_on > 0.5f) ? lerp(0.0f, 2.0f, FX_param4) : 0.1f;
	return float4(hsv2rgb(float3(frac(u + t * hueSpd), 1, 1)), 1);
}
)";

static const char* g_VertexArt_Grid_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	float side = max(round(sqrt(vertexCount)), 1.0f);
	float col = fmod((float)logicalIndex, side);
	float row = floor((float)logicalIndex / side);
	float x = (col / max(side - 1.0f, 1.0f)) * 2.0f - 1.0f;
	float y = (row / max(side - 1.0f, 1.0f)) * 2.0f - 1.0f;
	float wobble = (FX_params_on > 0.5f) ? FX_param4 : 0.05f;
	x += sin(t + row) * 0.05f * wobble;
	y += cos(t + col) * 0.05f * wobble;
	return float4(x, y, 0, 1);
}
float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	float side = max(round(sqrt(vertexCount)), 1.0f);
	float col = fmod((float)logicalIndex, side);
	float row = floor((float)logicalIndex / side);
	float hue = frac((col + row) / max(side * 2.0f, 1.0f) + t * 0.1f);
	return float4(hsv2rgb(float3(hue, 0.8f, 1)), 1);
}
)";

static const char* g_VertexArt_RadialBurst_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	float u = (float)logicalIndex / max(vertexCount, 1.0f);
	float angle = u * 6.2831853f;
	float pulseSpeed = (FX_params_on > 0.5f) ? lerp(0.5f, 6.0f, FX_param4) : 2.0f;
	float radius = 0.3f + 0.5f * abs(sin(t * pulseSpeed + angle * 3.0f));
	float aspect = FX_Height / max(FX_Width, 1.0f);
	return float4(cos(angle) * radius, sin(angle) * radius * aspect, 0, 1);
}
float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	float u = (float)logicalIndex / max(vertexCount, 1.0f);
	return float4(hsv2rgb(float3(frac(u + t * 0.05f), 1, 1)), 1);
}
)";

/*
    Converted from the supplied GLSL/Shadertoy-style shader.

    The original sampled a "sound" texture. The VirtualDJ vertex-art pipeline
    does not expose that texture to these functions, so snd is replaced with a
    deterministic audio-like envelope driven by time and FX_param4/5. The
    geometry, circle packing, group offsets, rotations, scaling, hashing and
    colour logic are otherwise retained.

    NUM_POINTS_PER_CIRCLE = 48 * 6 = 288.
    The shader expects POINTS topology.
*/
static const char* g_VertexArt_CircleGroups_Source = R"(
#define VA_PI 3.14159265358979323846f
#define VA_EDGE_POINTS 48.0f
#define VA_POINTS_PER_CIRCLE 288.0f
#define VA_CIRCLES_PER_GROUP 2.0f

float va_hash(float p)
{
	float2 p2 = frac(float2(p * 5.3983f, p * 5.4427f));
	p2 += dot(p2.yx, p2.xy + float2(21.5351f, 14.3137f));
	return frac(p2.x * p2.y * 95.4337f);
}

float va_m1p1(float v) { return v * 2.0f - 1.0f; }

float va_easeInOutSine(float v)
{
	return -0.5f * (cos(VA_PI * v) - 1.0f);
}

float va_mixer(float v, float timeOff, float duration)
{
	v = fmod(v, duration * 2.0f);
	v -= timeOff;
	if (v > duration) v = duration + 1.0f - v;
	return va_easeInOutSine(clamp(v, 0.0f, 1.0f));
}

float va_audioEnvelope(float t, float groupId, float gv)
{
	// The original GLSL sampled Shadertoy's audio texture. VirtualDJ does not expose
	// that texture, so PixelShader8 supplies a smoothed current audio level instead;
	// when no audio callback has arrived yet, the C++ side supplies 1.0 so the shader remains visible.
	// Keep a small per-group modulation so all groups do not breathe identically.
	float seed = va_hash(groupId);
	float wobble = 0.75f + 0.25f * sin(t * 2.0f + seed * 17.0f);
	float snd = saturate(FX_AudioLevel * (0.70f + 0.30f * wobble));
	if (FX_params_on > 0.5f)
		snd = pow(max(snd, 0.0001f), lerp(0.65f, 1.8f, FX_param4));
	return snd;
}

void va_getCirclePoint(float id, float inner, float start, float end, out float3 pos)
{
	float outId = id - floor(id / 3.0f) * 2.0f - 1.0f;
	float ux = floor(id / 6.0f) + fmod(id, 2.0f);
	float vy = fmod(floor(id / 2.0f) + floor(id / 3.0f), 2.0f);
	float u = ux / VA_EDGE_POINTS;
	float v = lerp(inner, 1.0f, vy);
	float a = lerp(start, end, u) * VA_PI * 2.0f;
	pos = float3(cos(a) * v, sin(a) * v, 0.0f);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	float circleId = floor((float)logicalIndex / VA_POINTS_PER_CIRCLE);
	float groupId = floor(circleId / VA_CIRCLES_PER_GROUP);
	float pointId = fmod((float)logicalIndex, VA_POINTS_PER_CIRCLE);
	float sliceId = fmod(floor((float)logicalIndex / 6.0f), 2.0f);

	float numCircles = max(floor(vertexCount / VA_POINTS_PER_CIRCLE), 1.0f);
	float numGroups = max(floor(numCircles / VA_CIRCLES_PER_GROUP), 1.0f);

	float gv = groupId / numGroups;
	float cgId = fmod(circleId, VA_CIRCLES_PER_GROUP);
	float cgv = cgId / VA_CIRCLES_PER_GROUP;

	float tm = t - cgv * 0.2f;
	float snd = va_audioEnvelope(t, groupId, gv);

	float inner = lerp(0.0f, 1.0f - pow(snd, 4.0f), cgId);

	float3 pos;
	va_getCirclePoint(pointId, inner, 0.0f, 1.0f, pos);
	pos.z = cgv;

	float gDown = max(floor(sqrt(numGroups)), 1.0f);
	float gAcross = max(floor(numGroups / gDown), 1.0f);

	float3 offset0 = float3(
		fmod(groupId, gAcross) - (gAcross - 1.0f) / 2.0f,
		floor(groupId / gAcross) - (gDown - 1.0f) / 2.0f,
		0.0f) * 0.2f;

	float ang = gv * 10.0f;
	float3 offset1 = float3(cos(ang), sin(ang), 0.0f) * gv * 0.5f;

	float3 offset2 =
		(float3(va_hash(groupId), va_hash(groupId * 0.37f), 0.0f) * 2.0f - 1.0f) * 0.8f;

	ang = gv * 20.0f;
	float rad = floor(groupId / pow(2.0f, gv + 3.0f));
	float3 offset3 = float3(cos(ang), sin(ang), 0.0f) * lerp(0.3f, 0.7f, rad);

	// The supplied GLSL has "float m = 0.;tm;" which is effectively a
	// no-op expression in GLSL. The intended animation is clearly tm, so use
	// the elapsed shader time here.
	float m = tm;
	float mix01 = va_mixer(m, 0.0f, 3.0f);
	float mix23 = va_mixer(m, 0.0f, 3.0f);
	float mix0123 = va_mixer(m, 0.0f, 6.0f);

	float3 offset = lerp(
		lerp(offset0, offset1, mix01),
		lerp(offset2, offset3, mix23),
		mix0123);

	float aspect = FX_Width / max(FX_Height, 1.0f);

	// Preserve the original GLSL matrix multiplication order:
	// scale -> translate(offset) -> rotateZ -> translate(0.25) -> aspect.
	float sp = pow(snd, 5.0f);
	float scaleK = lerp(sp, 1.0f - sp, cgId) * 0.1f + sliceId * 0.0f;

	float3 p = pos * scaleK;
	p += offset;

	float cs = cos(-t * 0.5f);
	float sn = sin(-t * 0.5f);
	p = float3(cs * p.x - sn * p.y, sn * p.x + cs * p.y, p.z);

	p += float3(0.25f, 0.0f, 0.0f);
	p.y *= aspect;

	return float4(p.xy, p.z * 0.02f, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	float circleId = floor((float)logicalIndex / VA_POINTS_PER_CIRCLE);
	float groupId = floor(circleId / VA_CIRCLES_PER_GROUP);
	float numCircles = max(floor(vertexCount / VA_POINTS_PER_CIRCLE), 1.0f);
	float numGroups = max(floor(numCircles / VA_CIRCLES_PER_GROUP), 1.0f);
	float gv = groupId / numGroups;
	float cgId = fmod(circleId, VA_CIRCLES_PER_GROUP);
	float cgv = cgId / VA_CIRCLES_PER_GROUP;

	float tm = t - cgv * 0.2f;
	float snd = va_audioEnvelope(t, groupId, gv);

	float hue = tm * 0.0f + lerp(0.0f, 20.2f, va_hash(groupId * 0.23f));
	float sat = 1.0f - pow(snd, 5.0f);
	float val = step(0.8f, snd);

	// Alpha is intentional here:
	//   val == 1 -> foreground colour
	//   val == 0 -> the shader's own dark/background state
	// PixelShader8 maps that alpha to Dial 3 / Dial 2 respectively.
	return float4(hsv2rgb(float3(frac(hue), sat, val)), val);
}
)";


/* splot: faithful SM5 conversion of the supplied VertexShaderArt GLSL. */
static const char* g_VertexArt_Splot_Source = R"(
#define VA_PI 3.14159265358979323846f
#define VA_SEGS 16.0f
#define VA_PPS (VA_SEGS * (VA_SEGS * 0.5f) * 6.0f)
#define VA_PPAIR (VA_PPS * 2.0f)

float va_hash(float p)
{
	float2 p2 = frac(float2(p * 5.3983f, p * 5.4427f));
	p2 += dot(p2.yx, p2.xy + float2(21.5351f, 14.3137f));
	return frac(p2.x * p2.y * 95.4337f);
}

float va_m1p1(float v) { return v * 2.0f - 1.0f; }

float3 va_splotSphere(float id)
{
	uint vertex = (uint)fmod(id, 6.0f);
	float v = (id - (float)vertex) / 6.0f;

	float a1 = fmod(v, VA_SEGS);
	v = (v - a1) / VA_SEGS;
	float a2 = v - (VA_SEGS / 4.0f);

	// Uniform CCW winding order lookup for the 6-vertex quad
	static const float2 QUAD_OFFSETS[6] = {
		float2(0.0f, 0.0f), // Tri 1: Bottom-Left
		float2(1.0f, 0.0f), // Tri 1: Bottom-Right
		float2(0.0f, 1.0f), // Tri 1: Top-Left

		float2(1.0f, 0.0f), // Tri 2: Bottom-Right
		float2(1.0f, 1.0f), // Tri 2: Top-Right (re-ordered for CCW)
		float2(0.0f, 1.0f)  // Tri 2: Top-Left
	};

	a1 += QUAD_OFFSETS[vertex].x;
	a2 += QUAD_OFFSETS[vertex].y;

	a1 = a1 / VA_SEGS * 2.0f * VA_PI;
	a2 = a2 / VA_SEGS * 2.0f * VA_PI;

	return float3(cos(a1) * cos(a2), sin(a2), sin(a1) * cos(a2));
}

// Exact equivalent of the GLSL persp() + inverse(lookAt()) used by the site.
float2 va_projectSplot(float3 p, float3 eye, float3 target, float3 up, float aspect)
{
	float3 zAxis = normalize(eye - target);
	float3 xAxis = normalize(cross(up, zAxis));
	float3 yAxis = cross(zAxis, xAxis);
	float3 d = p - eye;

	float vx = dot(d, xAxis);
	float vy = dot(d, yAxis);
	float vz = dot(d, zAxis);

	float f = tan(VA_PI * 0.5f - 0.5f * radians(45.0f));
	float clipX = (f / aspect) * vx;
	float clipY = f * vy;
	float clipW = -vz;

	return float2(clipX / clipW, clipY / clipW);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	float vid = (float)logicalIndex;
	float pointsPerSphere = VA_PPS;
	float pointsPerPair = VA_PPAIR;
	float sphereId = floor(vid / pointsPerSphere);
	float pairId = floor(vid / pointsPerPair);
	float numPairs = max(floor(vertexCount / pointsPerPair), 1.0f);
	float su = pairId / numPairs;

	// Original sound texture sampling
	float snd0 = sound.SampleLevel(soundSampler, float2(su * 0.2f, 0.0f), 0.0f);

	float cangle = t * va_m1p1(va_hash(pairId)) * 2.0f;
	float c = cos(cangle);
	float s = sin(cangle);
	float r = 2.0f;
	float3 cameraPos = float3(c * r, sin(t * 0.57f), s * r);
	float3 cameraTarget = float3(0.0f, 0.0f, 0.0f);
	float3 cameraUp = float3(0.0f, 1.0f, 0.0f);

	float3 center = float3(
		va_m1p1(va_hash(pairId * 0.43f)),
		va_m1p1(va_hash(pairId * 1.39f)),
		va_m1p1(va_hash(pairId * 2.11f)));

	float scaleK = lerp(0.25f, 0.6f, va_hash(pairId * 0.37f)) * pow(max(snd0, 0.0f), 2.0f);
	float3 world = center + va_splotSphere(vid) * scaleK;

	float aspect = FX_Width / max(FX_Height, 1.0f);
	float2 eclip = va_projectSplot(world, cameraPos, cameraTarget, cameraUp, aspect);
	float2 cclip = va_projectSplot(center, cameraPos, cameraTarget, cameraUp, aspect);

	float back = 1.0f - fmod(sphereId, 2.0f);
	float2 dir = normalize(eclip - cclip) / float2(aspect, 1.0f) * back;
	float2 clip = eclip + dir * 0.04f;

	// Preserve the site's deliberate two-layer ordering: black sphere at 0.1,
	// white sphere at 0.0, with the black layer slightly expanded in XY.
	return float4(clip, back * 0.1f, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	float sphereId = floor((float)logicalIndex / VA_PPS);
	float back = 1.0f - fmod(sphereId, 2.0f);
	return float4(lerp(float3(1.0f, 1.0f, 1.0f),
					   float3(0.0f, 0.0f, 0.0f),
					   step(0.5f, back)), 1.0f);
}
)";

/* splot2: color inverted */
static const char* g_VertexArt_Splot_Source2 = R"(
#define VA_PI 3.14159265358979323846f
#define VA_SEGS 16.0f
#define VA_PPS (VA_SEGS * (VA_SEGS * 0.5f) * 6.0f)
#define VA_PPAIR (VA_PPS * 2.0f)

float va_hash(float p)
{
	float2 p2 = frac(float2(p * 5.3983f, p * 5.4427f));
	p2 += dot(p2.yx, p2.xy + float2(21.5351f, 14.3137f));
	return frac(p2.x * p2.y * 95.4337f);
}

float va_m1p1(float v) { return v * 2.0f - 1.0f; }

float3 va_splotSphere(float id)
{
	uint vertex = (uint)fmod(id, 6.0f);
	float v = (id - (float)vertex) / 6.0f;

	float a1 = fmod(v, VA_SEGS);
	v = (v - a1) / VA_SEGS;
	float a2 = v - (VA_SEGS / 4.0f);

	// Uniform CCW winding order lookup for the 6-vertex quad
	static const float2 QUAD_OFFSETS[6] = {
		float2(0.0f, 0.0f), // Tri 1: Bottom-Left
		float2(1.0f, 0.0f), // Tri 1: Bottom-Right
		float2(0.0f, 1.0f), // Tri 1: Top-Left

		float2(1.0f, 0.0f), // Tri 2: Bottom-Right
		float2(1.0f, 1.0f), // Tri 2: Top-Right (re-ordered for CCW)
		float2(0.0f, 1.0f)  // Tri 2: Top-Left
	};

	a1 += QUAD_OFFSETS[vertex].x;
	a2 += QUAD_OFFSETS[vertex].y;

	a1 = a1 / VA_SEGS * 2.0f * VA_PI;
	a2 = a2 / VA_SEGS * 2.0f * VA_PI;

	return float3(cos(a1) * cos(a2), sin(a2), sin(a1) * cos(a2));
}

// Exact equivalent of the GLSL persp() + inverse(lookAt()) used by the site.
float2 va_projectSplot(float3 p, float3 eye, float3 target, float3 up, float aspect)
{
	float3 zAxis = normalize(eye - target);
	float3 xAxis = normalize(cross(up, zAxis));
	float3 yAxis = cross(zAxis, xAxis);
	float3 d = p - eye;

	float vx = dot(d, xAxis);
	float vy = dot(d, yAxis);
	float vz = dot(d, zAxis);

	float f = tan(VA_PI * 0.5f - 0.5f * radians(45.0f));
	float clipX = (f / aspect) * vx;
	float clipY = f * vy;
	float clipW = -vz;

	return float2(clipX / clipW, clipY / clipW);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	float vid = (float)logicalIndex;
	float pointsPerSphere = VA_PPS;
	float pointsPerPair = VA_PPAIR;
	float sphereId = floor(vid / pointsPerSphere);
	float pairId = floor(vid / pointsPerPair);
	float numPairs = max(floor(vertexCount / pointsPerPair), 1.0f);
	float su = pairId / numPairs;

	// Original sound texture sampling
	float snd0 = sound.SampleLevel(soundSampler, float2(su * 0.2f, 0.0f), 0.0f);

	float cangle = t * va_m1p1(va_hash(pairId)) * 2.0f;
	float c = cos(cangle);
	float s = sin(cangle);
	float r = 2.0f;
	float3 cameraPos = float3(c * r, sin(t * 0.57f), s * r);
	float3 cameraTarget = float3(0.0f, 0.0f, 0.0f);
	float3 cameraUp = float3(0.0f, 1.0f, 0.0f);

	float3 center = float3(
		va_m1p1(va_hash(pairId * 0.43f)),
		va_m1p1(va_hash(pairId * 1.39f)),
		va_m1p1(va_hash(pairId * 2.11f)));

	float scaleK = lerp(0.25f, 0.6f, va_hash(pairId * 0.37f)) * pow(max(snd0, 0.0f), 2.0f);
	float3 world = center + va_splotSphere(vid) * scaleK;

	float aspect = FX_Width / max(FX_Height, 1.0f);
	float2 eclip = va_projectSplot(world, cameraPos, cameraTarget, cameraUp, aspect);
	float2 cclip = va_projectSplot(center, cameraPos, cameraTarget, cameraUp, aspect);

	float back = 1.0f - fmod(sphereId, 2.0f);
	float2 dir = normalize(eclip - cclip) / float2(aspect, 1.0f) * back;
	float2 clip = eclip + dir * 0.04f;

	return float4(clip, back * 0.1f, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	float sphereId = floor((float)logicalIndex / VA_PPS);
	float back = 1.0f - fmod(sphereId, 2.0f);
	
	// Inverted: white becomes black, black becomes white
	return float4(lerp(float3(0.0f, 0.0f, 0.0f),
                       float3(1.0f, 1.0f, 1.0f),
                       step(0.5f, back)), 1.0f);
}
)";

/* sput: supplied GLSL converted to HLSL/SM5. */
static const char* g_VertexArt_Sput_Source = R"(
#define VA_PI 3.14159265358979323846f
#define VA_EDGE 256.0f
#define VA_DIV (VA_EDGE*6.0f)
#define VA_CIRCLE (2.0f*VA_DIV)
float va_hash2(float p)
{
	float2 q=frac(float2(p*5.3983f,p*5.4427f));
	q+=dot(q.yx,q.xy+float2(21.5351f,14.3137f));
	return frac(q.x*q.y*95.4337f);
}
float va_m1(float v)
{
	return v*2.0f-1.0f;
}
float va_audio2(float t,float u)
{
	return saturate(FX_AudioLevel*(0.8f+0.2f*sin(t*2.0f+u*11.0f)));
}
float3 va_circle(float id,float inner,float start,float end)
{
	float edge=fmod(id,VA_DIV);
	float ux=floor(edge/6.0f)+fmod(edge,2.0f);
	float vy=fmod(floor(id/2.0f)+floor(id/3.0f),2.0f);
	float sub=floor(id/VA_DIV);float subV=sub;
	float level=subV+vy;
	float u=ux/VA_EDGE;
	float v=lerp(inner,1.0f,level);
	float a=lerp(start,end,u)*VA_PI*2.0f;
	return float3(cos(a)*v,sin(a)*v,0);
}
float4 GetPosition(uint logicalIndex,float vertexCount,float t)
{
	float circleId=floor((float)logicalIndex/VA_CIRCLE);
	float pointId=fmod((float)logicalIndex,VA_CIRCLE);
	float numCircles=max(floor(vertexCount/VA_CIRCLE),1.0f);
	float cu=circleId/numCircles;
	float edge=fmod((float)logicalIndex,VA_DIV);
	float ux=floor(edge/6.0f)+fmod(edge,2.0f);
	float u2=floor(edge/6.0f)/VA_EDGE;
	float snd=va_audio2(t,va_hash2(u2));
	float inner=lerp(0.5f,1.0f,pow(snd+0.3f,5.0f));
	float start=frac(va_hash2(circleId*0.33f));
	float3 pos=va_circle(pointId,inner,start,start+1.0f);
	float3 off=float3(va_m1(va_hash2(circleId*floor(t*1.2f)*0.123f)),va_m1(va_hash2(circleId*0.37f)),-va_m1(circleId/numCircles));
	float aspect=FX_Width/max(FX_Height,1.0f);float scaleK=lerp(0.2f,0.3f,snd);
	pos*=scaleK;pos+=off;
	pos.y*=aspect;
	return float4(pos,1);
}
float4 GetColor(uint logicalIndex,float vertexCount,float t)
{
	float circleId=floor((float)logicalIndex/VA_CIRCLE);
	float edge=fmod((float)logicalIndex,VA_DIV);
	float u2=floor(edge/6.0f)/VA_EDGE;
	float snd=va_audio2(t,va_hash2(u2));
	float3 cc=lerp(float3(1,1,1),float3(0,0,0),fmod(circleId,2.0f));
	float3 fl=lerp(float3(0,1,1),float3(0.5f,1,1),fmod(t*60.0f,2.0f));
	float3 c2=lerp(cc,fl,step(0.8f,snd));
	return float4(c2,1);
}
)";

/* sput2: calibrated for -9 to -14 dBFS response at -3 dBFS input */
static const char* g_VertexArt_Sput_Source2 = R"(
#define VA_PI 3.14159265358979323846f
#define VA_EDGE 256.0f
#define VA_DIV (VA_EDGE*6.0f)
#define VA_CIRCLE (2.0f*VA_DIV)

float va_hash2(float p)
{
	float2 q = frac(float2(p * 5.3983f, p * 5.4427f));
	q += dot(q.yx, q.xy + float2(21.5351f, 14.3137f));
	return frac(q.x * q.y * 95.4337f);
}

float va_m1(float v)
{
	return v * 2.0f - 1.0f;
}

float va_audio2(float t, float u)
{
	// 0.37x multiplier scales -3 dBFS tracks down to the -9 dBFS .. -14 dBFS response window
	return saturate(FX_AudioLevel * 0.825f * (0.8f + 0.2f * sin(t * 2.0f + u * 11.0f)));
}

float3 va_circle(float id, float inner, float start, float end)
{
	float edge = fmod(id, VA_DIV);
	float ux = floor(edge / 6.0f) + fmod(edge, 2.0f);
	float vy = fmod(floor(id / 2.0f) + floor(id / 3.0f), 2.0f);
	float sub = floor(id / VA_DIV);
	float subV = sub;
	float level = subV + vy;
	float u = ux / VA_EDGE;
	float v = lerp(inner, 1.0f, level);
	float a = lerp(start, end, u) * VA_PI * 2.0f;
	return float3(cos(a) * v, sin(a) * v, 0.0f);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	float circleId = floor((float)logicalIndex / VA_CIRCLE);
	float pointId = fmod((float)logicalIndex, VA_CIRCLE);
	float numCircles = max(floor(vertexCount / VA_CIRCLE), 1.0f);
	float cu = circleId / numCircles;
	float edge = fmod((float)logicalIndex, VA_DIV);
	float ux = floor(edge / 6.0f) + fmod(edge, 2.0f);
	float u2 = floor(edge / 6.0f) / VA_EDGE;
	float snd = va_audio2(t, va_hash2(u2));
	float inner = lerp(0.5f, 1.0f, pow(snd + 0.3f, 5.0f));
	float start = frac(va_hash2(circleId * 0.33f));
	float3 pos = va_circle(pointId, inner, start, start + 1.0f);
	float3 off = float3(va_m1(va_hash2(circleId * floor(t * 1.2f) * 0.123f)), va_m1(va_hash2(circleId * 0.37f)), -va_m1(circleId / numCircles));
	float aspect = FX_Width / max(FX_Height, 1.0f);
	float scaleK = lerp(0.2f, 0.3f, snd);
	pos *= scaleK;
	pos += off;
	pos.y *= aspect;
	return float4(pos, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	float circleId = floor((float)logicalIndex / VA_CIRCLE);
	float edge = fmod((float)logicalIndex, VA_DIV);
	float u2 = floor(edge / 6.0f) / VA_EDGE;
	float snd = va_audio2(t, va_hash2(u2));
	float3 cc = lerp(float3(1.0f, 1.0f, 1.0f), float3(0.0f, 0.0f, 0.0f), fmod(circleId, 2.0f));
	float3 fl = lerp(float3(0.0f, 1.0f, 1.0f), float3(0.5f, 1.0f, 1.0f), fmod(t * 60.0f, 2.0f));
	float3 c2 = lerp(cc, fl, step(0.8f, snd));
	return float4(c2, 1.0f);
}
)";

/* discus: supplied GLSL converted to HLSL/SM5. */
static const char* g_VertexArt_Discus_Source = R"(
#define VA_PI 3.14159265358979323846f
#define VA_EDGE_D 256.0f
#define VA_DIV_D (VA_EDGE_D*6.0f)
#define VA_CIRCLE_D (2.0f*VA_DIV_D)
float dhash(float p)
{
	float2 q=frac(float2(p*5.3983f,p*5.4427f));
	q+=dot(q.yx,q.xy+float2(21.5351f,14.3137f));
	return frac(q.x*q.y*95.4337f);
}
float dm1(float v)
{
	return v*2.0f-1.0f;
}
float daudio(float t,float u)
{
	return saturate(FX_AudioLevel*(0.8f+0.2f*sin(t*2.3f+u*13.0f)));
}
float3 dcircle(float id,float inner,float start,float end)
{
	float edge=fmod(id,VA_DIV_D);
	float ux=floor(edge/6.0f)+fmod(edge,2.0f);
	float vy=fmod(floor(id/2.0f)+floor(id/3.0f),2.0f);
	float sub=floor(id/VA_DIV_D);
	float subV=sub;
	float level=subV+vy;
	float u=ux/VA_EDGE_D;
	float v=lerp(inner,1.0f,level);
	float a=lerp(start,end,u)*VA_PI*2.0f;
	return float3(cos(a)*v,sin(a)*v,0);
}
float4 GetPosition(uint logicalIndex,float vertexCount,float t)
{
	float circleId=floor((float)logicalIndex/VA_CIRCLE_D);
	float pointId=fmod((float)logicalIndex,VA_CIRCLE_D);
	float numCircles=max(floor(vertexCount/VA_CIRCLE_D),1.0f);
	float edge=fmod((float)logicalIndex,VA_DIV_D);
	float ux=floor(edge/6.0f)+fmod(edge,2.0f);
	float u2=floor(edge/6.0f)/VA_EDGE_D;
	float snd=daudio(t,dhash(u2));
	float inner=lerp(0.5f,1.0f,pow(snd+0.3f,5.0f));
	float start=frac(dhash(circleId*0.33f));
	float3 pos=dcircle(pointId,inner,start,start+1.0f);
	float3 off=float3(dm1(dhash(circleId*floor(t*1.2f)*0.123f)),dm1(dhash(circleId*0.37f)),-dm1(circleId/numCircles));
	float aspect=FX_Width/max(FX_Height,1.0f);
	float scaleK=lerp(0.2f,0.3f,snd);
	pos*=scaleK;pos+=off;
	pos.y*=aspect;
	return float4(pos,1);
}
float4 GetColor(uint logicalIndex,float vertexCount,float t)
{
	float circleId=floor((float)logicalIndex/VA_CIRCLE_D);
	float edge=fmod((float)logicalIndex,VA_DIV_D);
	float u2=floor(edge/6.0f)/VA_EDGE_D;
	float snd=daudio(t,dhash(u2));
	float3 cc=lerp(float3(1,1,1),float3(0,0,0),fmod(circleId,2.0f));
	float3 fl=lerp(float3(0,1,1),float3(0.5f,1,1),fmod(t*60.0f,2.0f));
	float3 c2=lerp(cc,fl,step(0.8f,snd));
return float4(c2,1);
}
)";

/* g_VertexArt_Discus2_Source: discus2 by gman */
static const char* g_VertexArt_Discus2_Source = R"(
#define VA_PI 3.14159265358979323846f
#define NUM_EDGE_POINTS_PER_CIRCLE 48.0f
#define NUM_POINTS_PER_CIRCLE (NUM_EDGE_POINTS_PER_CIRCLE * 6.0f)
#define NUM_CIRCLES_PER_GROUP 2.0f

float va_mod(float x, float y)
{
	return x - y * floor(x / y);
}

float va_hash(float p)
{
	float2 p2 = frac(float2(p * 5.3983f, p * 5.4427f));
	p2 += dot(p2.yx, p2.xy + float2(21.5351f, 14.3137f));
	return frac(p2.x * p2.y * 95.4337f);
}

float va_easeInOutSine(float t)
{
	return -0.5f * (cos(VA_PI * t) - 1.0f);
}

float va_mixer(float t, float timeOff, float duration)
{
	t = va_mod(t, duration * 2.0f);
	t = t - timeOff;
	if (t > duration)
	{
		t = duration + 1.0f - t;
	}
	return va_easeInOutSine(clamp(t, 0.0f, 1.0f));
}

float3 va_hsv2rgb(float3 c)
{
	c.yz = clamp(c.yz, 0.0f, 1.0f);
	float4 K = float4(1.0f, 2.0f / 3.0f, 1.0f / 3.0f, 3.0f);
	float3 p = abs(frac(c.xxx + K.xyz) * 6.0f - K.www);
	return c.z * lerp(K.xxx, clamp(p - K.xxx, 0.0f, 1.0f), c.y);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	float vId = (float)logicalIndex;
	float circleId = floor(vId / NUM_POINTS_PER_CIRCLE);
	float groupId = floor(circleId / NUM_CIRCLES_PER_GROUP);
	float pointId = va_mod(vId, NUM_POINTS_PER_CIRCLE);
	float sliceId = va_mod(floor(vId / 6.0f), 2.0f);

	float numCircles = max(floor(vertexCount / NUM_POINTS_PER_CIRCLE), 1.0f);
	float numGroups = max(floor(numCircles / NUM_CIRCLES_PER_GROUP), 1.0f);
	float gv = groupId / numGroups;
	float cgId = va_mod(circleId, NUM_CIRCLES_PER_GROUP);
	float cgv = cgId / NUM_CIRCLES_PER_GROUP;

	float tm = t - cgv * 0.2f;
	float su = va_hash(groupId);
	float snd = sound.SampleLevel(soundSampler, float2(lerp(0.01f, 0.14f, su), gv * 0.05f), 0.0f).a;

	// Circle point calculation
	float ux = floor(pointId / 6.0f) + va_mod(pointId, 2.0f);
	float vy = va_mod(floor(pointId / 2.0f) + floor(pointId / 3.0f), 2.0f);
	float u = ux / NUM_EDGE_POINTS_PER_CIRCLE;
	float inner = lerp(0.0f, 1.0f - pow(abs(snd), 4.0f), cgId);
	float v = lerp(inner, 1.0f, vy);
	float a = u * VA_PI * 2.0f;

	float3 pos = float3(cos(a) * v, sin(a) * v, cgv);

	// Offsets
	float gDown = floor(sqrt(numGroups));
	float gAcross = floor(numGroups / max(gDown, 1.0f));
	float3 offset0 = float3(
		va_mod(groupId, gAcross) - (gAcross - 1.0f) / 2.0f,
		floor(groupId / max(gAcross, 1.0f)) - (gDown - 1.0f) / 2.0f,
		0.0f
	) * 0.2f;

	float ang = gv * 10.0f;
	float3 offset1 = float3(cos(ang), sin(ang), 0.0f) * gv * 0.5f;

	float3 offset2 = (float3(va_hash(groupId), va_hash(groupId * 0.37f), 0.0f) * 2.0f - 1.0f) * 0.8f;

	ang = gv * 20.0f;
	float rad = floor(groupId / pow(2.0f, gv + 3.0f));
	float3 offset3 = float3(cos(ang), sin(ang), 0.0f) * lerp(0.3f, 0.7f, rad);

	float m = 0.0f;
	float mix01 = va_mixer(m, 0.0f, 3.0f);
	float mix23 = va_mixer(m, 0.0f, 3.0f);
	float mix0123 = va_mixer(m, 0.0f, 6.0f);

	float3 offset = lerp(
		lerp(offset0, offset1, mix01),
		lerp(offset2, offset3, mix23),
		mix0123
	);

	float aspect = FX_Width / max(FX_Height, 1.0f);
	float sp = pow(abs(snd), 5.0f);
	float s = lerp(sp, 1.0f - sp, cgId) * 0.1f + sliceId * 0.0f;

	// Transformation matrix application
	// 1. Scale uniform
	pos *= s;

	// 2. Translate by offset
	pos += offset;

	// 3. Rotate Z by -t * 0.5
	float rotAngle = -t * 0.5f;
	float cosRot = cos(rotAngle);
	float sinRot = sin(rotAngle);
	pos = float3(
		pos.x * cosRot - pos.y * sinRot,
		pos.x * sinRot + pos.y * cosRot,
		pos.z
	);

	// 4. Translate by vec3(0.25, 0, 0)
	pos.x += 0.25f;

	// 5. Scale aspect
	pos.y *= aspect;

	return float4(pos, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	float vId = (float)logicalIndex;
	float circleId = floor(vId / NUM_POINTS_PER_CIRCLE);
	float groupId = floor(circleId / NUM_CIRCLES_PER_GROUP);

	float numCircles = max(floor(vertexCount / NUM_POINTS_PER_CIRCLE), 1.0f);
	float numGroups = max(floor(numCircles / NUM_CIRCLES_PER_GROUP), 1.0f);
	float gv = groupId / numGroups;

	float su = va_hash(groupId);
	float snd = sound.SampleLevel(soundSampler, float2(lerp(0.01f, 0.14f, su), gv * 0.05f), 0.0f).a;

	float hue = lerp(0.0f, 20.2f, va_hash(groupId * 0.23f));
	float sat = 1.0f - pow(abs(snd), 5.0f);
	float val = step(0.8f, snd);

	float3 rgb = va_hsv2rgb(float3(hue, sat, val));
	return float4(rgb, 1.0f);
}
)";

// VertexShaderArt "wave" / lotus-lines: supplied GLSL converted to HLSL/SM5.
static const char* g_VertexArt_LotusLines_Source = R"(
#define VA_PI 3.14159265358979323846f
#define VA_POINTS_AROUND_CIRCLE 240.0f
#define VA_POINTS_PER_CIRCLE (VA_POINTS_AROUND_CIRCLE * 2.0f)

float va_hash(float p)
{
	float2 p2 = frac(float2(p * 5.3983f, p * 5.4427f));
	p2 += dot(p2.yx, p2.xy + float2(21.5351f, 14.3137f));
	return frac(p2.x * p2.y * 95.4337f);
}

float3 va_hsv2rgb(float3 c)
{
	c = float3(c.x, clamp(c.yz, 0.0f, 1.0f));
	float4 K = float4(1.0f, 2.0f / 3.0f, 1.0f / 3.0f, 3.0f);
	float3 p = abs(frac(c.xxx + K.xyz) * 6.0f - K.www);
	return c.z * lerp(K.xxx, clamp(p - K.xxx, 0.0f, 1.0f), c.y);
}

float va_sound(float u, float row)
{
	return sound.SampleLevel(soundSampler, float2(u, row), 0.0f);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	float pointsPerCircle = VA_POINTS_PER_CIRCLE;
	float numCircles = max(floor(vertexCount / pointsPerCircle), 1.0f);
	float circleId = floor((float)logicalIndex / pointsPerCircle);
	float vId = fmod((float)logicalIndex, pointsPerCircle);
	float pointId = floor(vId / 2.0f) + fmod(vId, 2.0f);
	float pointV = pointId / (VA_POINTS_AROUND_CIRCLE - 1.0f);
	float circleV = circleId / max(numCircles - 1.0f, 1.0f);

	float odd = fmod(circleId, 2.0f);
	float quad = fmod(floor(circleId / 2.0f), 2.0f);

	float tm = t * 4.0f - circleV;
	float angle = lerp(-VA_PI, VA_PI, pointV)
				+ sin(tm + pointV * VA_PI * 8.0f) * 0.05f;
	float c = cos(angle);
	float s = sin(angle);

	float aspect = FX_Width / max(FX_Height, 1.0f);
	float off = lerp(0.0f, 0.953f, circleV);

	float su = va_hash(pointV * 13.7f);
	float snd = va_sound(lerp(0.001f, 0.115f, su), circleV * 0.5f);
	float sq = va_sound(0.001f, 0.0f);

	float2 xy = float2(c, s) * lerp(1.0f, 1.0f + off, pow(max(snd, 0.0f), 5.0f));
	float scale = lerp(
		lerp(lerp(0.4f, 0.5f, circleV),
			 lerp(-0.4f, -0.3f, circleV), odd),
		lerp(lerp(0.1f, 0.15f, circleV),
			 lerp(-0.1f, -0.05f, circleV), odd),
		quad) + pow(max(sq, 0.0f), 10.0f) * 0.1f;

	return float4(xy * float2(1.0f, aspect) * scale, circleV, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	float pointsPerCircle = VA_POINTS_PER_CIRCLE;
	float numCircles = max(floor(vertexCount / pointsPerCircle), 1.0f);
	float circleId = floor((float)logicalIndex / pointsPerCircle);
	float circleV = circleId / max(numCircles - 1.0f, 1.0f);
	float odd = fmod(circleId, 2.0f);
	float quad = fmod(floor(circleId / 2.0f), 2.0f);

	float hue = 0.5f + odd * 0.5f + quad * 0.125f;
	float su = va_hash((floor(fmod((float)logicalIndex, pointsPerCircle) / 2.0f)
					   / (VA_POINTS_AROUND_CIRCLE - 1.0f)) * 13.7f);
	float snd = va_sound(lerp(0.001f, 0.115f, su), circleV * 0.5f);
	float value = 1.0f;

	return float4(va_hsv2rgb(float3(frac(hue), 1.0f, value)), 1.0f - circleV);
}
)";

// VertexShaderArt "dot art": supplied GLSL converted to HLSL/SM5.
static const char* g_VertexArt_DotArt_Source = R"(
#define VA_PI 3.14159265358979323846f
#define VA_EDGE_POINTS 36.0f
#define VA_POINTS_PER_CIRCLE (VA_EDGE_POINTS * 6.0f)
#define VA_CIRCLES_PER_GROUP 1.0f

float va_hash(float p)
{
	float2 p2 = frac(float2(p * 5.3983f, p * 5.4427f));
	p2 += dot(p2.yx, p2.xy + float2(21.5351f, 14.3137f));
	return frac(p2.x * p2.y * 95.4337f);
}

float3 va_hsv2rgb(float3 c)
{
	c = float3(c.x, clamp(c.yz, 0.0f, 1.0f));
	float4 K = float4(1.0f, 2.0f / 3.0f, 1.0f / 3.0f, 3.0f);
	float3 p = abs(frac(c.xxx + K.xyz) * 6.0f - K.www);
	return c.z * lerp(K.xxx, clamp(p - K.xxx, 0.0f, 1.0f), c.y);
}

/*
	TRIANGLE-SAFE conversion of the site's dot-art circle construction.

	The site emits 6 vertices per 36-sided circle sector.  Its helper produces
	one real triangle plus one degenerate triangle per sector.  Reconstruct
	that explicitly here instead of relying on the original helper's implicit
	vertex ordering; this makes the intended winding unambiguous on D3D11.

	For every 6-vertex sector:
	  0 = centre
	  1 = centre		  (degenerate half)
	  2 = outer_i
	  3 = centre
	  4 = outer_i
	  5 = outer_(i+1)	(real CCW triangle)

	Do NOT change this back to a generic quad winding pattern: this shader is
	a triangle-list radial fill, not a sphere/quad tessellation like splot.
*/
void va_getDotTrianglePoint(float localVertex, out float3 pos)
{
	float sector = floor(localVertex / 6.0f);
	float corner = fmod(localVertex, 6.0f);

	float a0 = sector / VA_EDGE_POINTS * VA_PI * 2.0f;
	float a1 = (sector + 1.0f) / VA_EDGE_POINTS * VA_PI * 2.0f;
	float3 centre = float3(0.0f, 0.0f, 0.0f);
	float3 outer0 = float3(cos(a0), sin(a0), 0.0f);
	float3 outer1 = float3(cos(a1), sin(a1), 0.0f);

	if (corner < 1.5f)
		pos = centre;
	else if (corner < 2.5f)
		pos = outer0;
	else if (corner < 4.5f)
		pos = (corner < 3.5f) ? centre : outer0;
	else
		pos = outer1;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	float circleId = floor((float)logicalIndex / VA_POINTS_PER_CIRCLE);
	float groupId = floor(circleId / VA_CIRCLES_PER_GROUP);
	float pointId = fmod((float)logicalIndex, VA_POINTS_PER_CIRCLE);
	float numCircles = max(floor(vertexCount / VA_POINTS_PER_CIRCLE), 1.0f);
	float numGroups = max(floor(numCircles / VA_CIRCLES_PER_GROUP), 1.0f);
	float gv = groupId / numGroups;
	float cgId = fmod(circleId, VA_CIRCLES_PER_GROUP);

	float gAcross = 64.0f;
	float gDown = max(floor(numGroups / gAcross), 1.0f);
	float gx = fmod(groupId, gAcross);
	float gy = floor(groupId / gAcross);

	float3 offset = float3(
		gx - (gAcross - 1.0f) / 2.0f + fmod(gy, 2.0f) * 0.5f,
		gy - (gDown - 1.0f) / 2.0f,
		0.0f) * 0.17f;

	float snd = sound.SampleLevel(soundSampler,
		float2(lerp(0.1f, 0.4f, gy / gDown), 0.0f), 0.0f);

	float3 pos;
	va_getDotTrianglePoint(pointId, pos);
	pos.z = cgId;

	float aspect = FX_Width / max(FX_Height, 1.0f);
	float sp = pow(lerp(0.0f, 1.2f, snd), 5.0f);

	float gvHash = va_hash(gv * 0.123f) - 0.5f;
	float angle = t * 1.1f * gv * gvHash;
	float cs = cos(angle);
	float sn = sin(angle);
	pos.xy = float2(cs * pos.x - sn * pos.y,
					sn * pos.x + cs * pos.y);

	float toff = floor(t * 0.1f + gv);
	float2 p1 = float2(va_hash(gv * 0.217f + toff), va_hash(gv * 0.712f));
	float2 p2 = float2(va_hash(gv * 0.473f + toff), va_hash(gv * 0.217f));
	float3 p3 = float3(lerp(p1, p2, frac(t * 0.3f + gv)) * 2.0f - 1.0f,
					   frac(gv + t * 0.1f));

	pos *= sp * 0.2f;
	pos += p3 + offset;
	pos.y *= aspect;

	return float4(pos, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	float circleId = floor((float)logicalIndex / VA_POINTS_PER_CIRCLE);
	float groupId = floor(circleId / VA_CIRCLES_PER_GROUP);
	float numCircles = max(floor(vertexCount / VA_POINTS_PER_CIRCLE), 1.0f);
	float numGroups = max(floor(numCircles / VA_CIRCLES_PER_GROUP), 1.0f);
	float gv = groupId / numGroups;
	float cgId = fmod(circleId, VA_CIRCLES_PER_GROUP);

	float snd = sound.SampleLevel(soundSampler,
		float2(lerp(0.1f, 0.4f, floor(groupId / 64.0f) /
					max(floor(numGroups / 64.0f), 1.0f)), 0.0f), 0.0f);

	float hue = 1.0f + cgId * 0.1f;
	float sat = step(0.68f, snd);
	float val = fmod(groupId, 2.0f);
	return float4(va_hsv2rgb(float3(frac(hue), sat, val)), 1.0f);
}
)";


/* dot-art: Exact site audio behavior with optional Gain knob */
static const char* g_VertexArt_DotArt_Source2 = R"(
#define VA_PI 3.14159265358979323846f
#define VA_EDGE_POINTS 36.0f
#define VA_POINTS_PER_CIRCLE (VA_EDGE_POINTS * 6.0f)
#define VA_CIRCLES_PER_GROUP 1.0f

// Adjust this if your audio input is too quiet (1.0 = 1:1 Exact Site Behavior)
#define AUDIO_GAIN 1.3f 

float va_hash(float p)
{
	float2 p2 = frac(float2(p * 5.3983f, p * 5.4427f));
	p2 += dot(p2.yx, p2.xy + float2(21.5351f, 14.3137f));
	return frac(p2.x * p2.y * 95.4337f);
}

float3 va_hsv2rgb(float3 c)
{
	c = float3(c.x, clamp(c.yz, 0.0f, 1.0f));
	float4 K = float4(1.0f, 2.0f / 3.0f, 1.0f / 3.0f, 3.0f);
	float3 p = abs(frac(c.xxx + K.xyz) * 6.0f - K.www);
	return c.z * lerp(K.xxx, clamp(p - K.xxx, 0.0f, 1.0f), c.y);
}

void va_getDotTrianglePoint(float localVertex, out float3 pos)
{
	float sector = floor(localVertex / 6.0f);
	float corner = fmod(localVertex, 6.0f);

	float a0 = sector / VA_EDGE_POINTS * VA_PI * 2.0f;
	float a1 = (sector + 1.0f) / VA_EDGE_POINTS * VA_PI * 2.0f;
	float3 centre = float3(0.0f, 0.0f, 0.0f);
	float3 outer0 = float3(cos(a0), sin(a0), 0.0f);
	float3 outer1 = float3(cos(a1), sin(a1), 0.0f);

	if (corner < 1.5f)
		pos = centre;
	else if (corner < 2.5f)
		pos = outer0;
	else if (corner < 4.5f)
		pos = (corner < 3.5f) ? centre : outer0;
	else
		pos = outer1;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	float circleId = floor((float)logicalIndex / VA_POINTS_PER_CIRCLE);
	float groupId = floor(circleId / VA_CIRCLES_PER_GROUP);
	float pointId = fmod((float)logicalIndex, VA_POINTS_PER_CIRCLE);
	
	float numCircles = floor(vertexCount / VA_POINTS_PER_CIRCLE);
	float numGroups = max(floor(numCircles / VA_CIRCLES_PER_GROUP), 1.0f);
	float gv = groupId / numGroups;
	float cgId = fmod(circleId, VA_CIRCLES_PER_GROUP);
	float cgv = cgId / VA_CIRCLES_PER_GROUP;

	float gAcross = 64.0f;
	float gDown = max(floor(numGroups / gAcross), 1.0f);
	float gy = floor(groupId / gAcross);

	// Raw site audio sampling math
	float snd = sound.SampleLevel(soundSampler, float2(lerp(0.1f, 0.4f, gy / gDown), 0.0f), 0.0f);
	snd = saturate(snd * AUDIO_GAIN);

	float3 pos;
	va_getDotTrianglePoint(pointId, pos);
	pos.z = cgv;

	// Exact site scale matrix: uniformScale(sp * .2)
	float sp = pow(lerp(0.0f, 1.2f, snd), 5.0f);
	pos *= (sp * 0.2f);

	// Exact site translation matrix: trans(p3)
	float toff = floor(t * 0.1f + gv);
	float2 p1 = float2(va_hash(gv * 0.217f + toff), va_hash(gv * 0.712f));
	float2 p2 = float2(va_hash(gv * 0.473f + toff), va_hash(gv * 0.217f));
	float3 p3 = float3(lerp(p1, p2, frac(t * 0.3f + gv)) * 2.0f - 1.0f, frac(gv + t * 0.1f));
	pos += p3;

	// Exact site rotation matrix: rotZ(...)
	float angle = t * 1.1f * gv * (va_hash(gv * 0.123f) - 0.5f);
	float cs = cos(angle);
	float sn = sin(angle);
	pos.xy = float2(cs * pos.x - sn * pos.y, sn * pos.x + cs * pos.y);

	// Exact site projection aspect ratio scale: scale(vec3(1, aspect, 1))
	float aspect = FX_Width / max(FX_Height, 1.0f);
	pos.y *= aspect;

	return float4(pos, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	float circleId = floor((float)logicalIndex / VA_POINTS_PER_CIRCLE);
	float groupId = floor(circleId / VA_CIRCLES_PER_GROUP);
	float numCircles = max(floor(vertexCount / VA_POINTS_PER_CIRCLE), 1.0f);
	float numGroups = max(floor(numCircles / VA_CIRCLES_PER_GROUP), 1.0f);
	float cgId = fmod(circleId, VA_CIRCLES_PER_GROUP);

	float gAcross = 64.0f;
	float gDown = max(floor(numGroups / gAcross), 1.0f);
	float gy = floor(groupId / gAcross);

	float snd = sound.SampleLevel(soundSampler, float2(lerp(0.1f, 0.4f, gy / gDown), 0.0f), 0.0f);
	snd = saturate(snd * AUDIO_GAIN);

	// Exact site color logic:
	float hue = 1.0f + cgId * 0.1f;
	float sat = lerp(0.0f, 1.0f, step(0.68f, snd));
	float val = fmod(groupId, 2.0f);
	return float4(va_hsv2rgb(float3(frac(hue), sat, val)), 1.0f);
}
)";



/* RED HEXDROPS 5: faithful SM5 conversion of the supplied VertexShaderArt GLSL. */
static const char* g_VertexArt_RedHexdrops5_Source = R"(
#define VA_PI 3.14159265358979323846f
#define VA_NUM_EDGE_POINTS_PER_CIRCLE 6.0f
#define VA_NUM_POINTS_PER_CIRCLE 36.0f
#define VA_NUM_CIRCLES_PER_GROUP 12.0f

float va_quant(float x, float y)
{
	return floor(x * y + 1e-4f) / y;
}

float3 va_quant3(float3 x, float y)
{
	return floor(x * y + 1e-4f) / y;
}

float3 va_hsv2rgb(float3 c)
{
	c = float3(c.x, clamp(c.yz, 0.0f, 1.0f));
	float4 K = float4(1.0f, 2.0f / 3.0f, 1.0f / 3.0f, 3.0f);
	float3 p = abs(frac(c.xxx + K.xyz) * 6.0f - K.www);
	return c.z * lerp(K.xxx, clamp(p - K.xxx, 0.0f, 1.0f), c.y);
}

float3 va_getCirclePoint(uint iid, float inner)
{
	// Pure uint arithmetic completely eliminates float-precision comb spikes
	uint ux_int = (iid / 6u) + (iid % 2u);
	uint vy_int = ((iid / 2u) + (iid / 3u)) % 2u;

	float u = (float)ux_int / VA_NUM_EDGE_POINTS_PER_CIRCLE;
	float v = lerp(inner, 1.0f, (float)vy_int);

	float a = u * VA_PI * 2.0f;
	return float3(cos(a) * v, sin(a) * v, 0.0f);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	uint vid = logicalIndex;
	uint pointId = vid % 36u;
	uint circleId = vid / 36u;
	uint groupId = circleId / 12u;
	uint cgId = circleId % 12u;

	float numCircles = max(floor(vertexCount / 36.0f), 1.0f);
	float numGroups = max(floor(numCircles / 12.0f), 1.0f);

	float gv = (float)groupId / numGroups;
	float cgv = (float)cgId / 12.0f;

	float gAcross = max(floor(sqrt(numGroups)), 1.0f);
	float gDown = max(floor(numGroups / gAcross), 1.0f);
	float gx = (float)(groupId % (uint)gAcross);
	float gy = floor((float)groupId / gAcross);

	float3 offset = float3(
		gx - (gAcross - 1.0f) * 0.5f + fmod(gy, 2.0f) * 0.5f,
		gy - (gDown - 1.0f) * 0.5f,
		cgv) * 0.17f;

	offset = va_quant3(offset, 4.0f);

	float2 soundUV = float2(lerp(0.5f, 0.2f, gv), cgv * 0.05f);
	float4 sndSample = sound.SampleLevel(soundSampler, soundUV, 0.0f);
	float snd = max(sndSample.r, sndSample.a);

	float inner = (sin(t + (float)groupId) * 0.5f + 0.5f) * 0.4f + 0.5f;
	float3 pos = va_getCirclePoint(pointId, inner);

	// Quantized Z rotation angle
	float groupMod = va_quant(fmod((float)groupId * 4.0f, 2.0f), 5.0f);
	float rotDir = lerp(-1.0f, 1.0f, groupMod);
	float rotAngle = va_quant(t, 1.0f) * rotDir;

	// Secondary animation translate and scale
	float gt = t + gv * VA_PI * 0.1f;
	float3 trans2 = float3(sin(-gt), cos(gt), 3.0f) * -0.005f * (1.0f - cgv * 2.50f);
	float scale2 = 0.123f * cgv + snd * 0.125f;

	// Closed-form algebraic transformation matching GLSL's 0.25 W-perspective divide
	float3 pLocal = pos * (scale2 * 4.0f) + trans2 + offset;

	// Apply Z rotation
	float c = cos(rotAngle);
	float s = sin(rotAngle);
	float3 pRot = float3(
		c * pLocal.x - s * pLocal.y,
		s * pLocal.x + c * pLocal.y,
		pLocal.z
	);

	// Apply aspect ratio correction and global 1.5 scaling
	float aspect = FX_Height / max(FX_Width, 1.0f);
	float4 clipPos = float4(
		pRot.x * aspect * 1.5f,
		pRot.y * 1.5f,
		pRot.z * 1.5f,
		1.0f
	);

	// Map Z into DirectX [0, W] clip space
	clipPos.z = 0.5f * (clipPos.z + clipPos.w);

	return clipPos;
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	uint vid = logicalIndex;
	uint circleId = vid / 36u;
	uint groupId = circleId / 12u;
	uint cgId = circleId % 12u;

	float numCircles = max(floor(vertexCount / 36.0f), 1.0f);
	float numGroups = max(floor(numCircles / 12.0f), 1.0f);
	float gv = (float)groupId / numGroups;
	float cgv = (float)cgId / 12.0f;

	float2 soundUV = float2(lerp(0.5f, 0.2f, gv), cgv * 0.05f);
	float4 sndSample = sound.SampleLevel(soundSampler, soundUV, 0.0f);
	float snd = max(sndSample.r, sndSample.a);

	float pump = step(0.45f, snd);
	float hue = 1.0f - (float)cgId * 1.05f + pump * 0.7f;
	float sat = fmod((float)cgId, 2.0f) + pump;
	float val = 1.0f - fmod((float)cgId + 1.0f, 7.0f);

	float3 rgb = va_hsv2rgb(float3(hue, sat, val));
	rgb = lerp(rgb, float3(1.0f, 0.0f, 0.0f), pump);

	return float4(rgb, 0.95f);
}
)";




static const char* g_VertexArt_RedHexdrops4_Source = R"(
#define VA_PI 3.14159265358979323846f
#define VA_NUM_EDGE_POINTS_PER_CIRCLE 6.0f
#define VA_NUM_POINTS_PER_CIRCLE 36.0f
#define VA_NUM_CIRCLES_PER_GROUP 12.0f

float va_quant(float x, float y)
{
	return floor(x * y + 1e-4f) / y;
}

float3 va_quant3(float3 x, float y)
{
	return floor(x * y + 1e-4f) / y;
}

float3 va_hsv2rgb(float3 c)
{
	c = float3(c.x, clamp(c.yz, 0.0f, 1.0f));
	float4 K = float4(1.0f, 2.0f / 3.0f, 1.0f / 3.0f, 3.0f);
	float3 p = abs(frac(c.xxx + K.xyz) * 6.0f - K.www);
	return c.z * lerp(K.xxx, clamp(p - K.xxx, 0.0f, 1.0f), c.y);
}

float3 va_getCirclePoint(uint iid, float inner)
{
	uint ux_int = (iid / 6u) + (iid % 2u);
	uint vy_int = ((iid / 2u) + (iid / 3u)) % 2u;

	float u = (float)ux_int / VA_NUM_EDGE_POINTS_PER_CIRCLE;
	float v = lerp(inner, 1.0f, (float)vy_int);

	float a = u * VA_PI * 2.0f;
	return float3(cos(a) * v, sin(a) * v, 0.0f);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	uint vid = logicalIndex;
	uint pointId = vid % 36u;
	uint circleId = vid / 36u;
	uint groupId = circleId / 12u;
	uint cgId = circleId % 12u;

	float numCircles = max(floor(vertexCount / 36.0f), 1.0f);
	float numGroups = max(floor(numCircles / 12.0f), 1.0f);

	float gv = (float)groupId / numGroups;
	float cgv = (float)cgId / 12.0f;

	float gAcross = max(floor(sqrt(numGroups)), 1.0f);
	float gDown = max(floor(numGroups / gAcross), 1.0f);
	float gx = (float)(groupId % (uint)gAcross);
	float gy = floor((float)groupId / gAcross);

	float3 offset = float3(
		gx - (gAcross - 1.0f) * 0.5f + fmod(gy, 2.0f) * 0.5f,
		gy - (gDown - 1.0f) * 0.5f,
		cgv) * 0.17f;

	offset = va_quant3(offset, 4.0f);

	float2 soundUV = float2(lerp(0.5f, 0.2f, gv), cgv * 0.05f);
	float4 sndSample = sound.SampleLevel(soundSampler, soundUV, 0.0f);
	float snd = max(sndSample.r, sndSample.a);

	float inner = (sin(t + (float)groupId) * 0.5f + 0.5f) * 0.4f + 0.5f;
	float3 pos = va_getCirclePoint(pointId, inner);

	float groupMod = va_quant(fmod((float)groupId * 4.0f, 2.0f), 5.0f);
	float rotDir = lerp(-1.0f, 1.0f, groupMod);
	float rotAngle = va_quant(t, 1.0f) * rotDir;

	float gt = t + gv * VA_PI * 0.1f;
	float3 trans2 = float3(sin(-gt), cos(gt), 3.0f) * -0.005f * (1.0f - cgv * 2.50f);
	float scale2 = 0.123f * cgv + snd * 0.125f;

	float3 pLocal = pos * (scale2 * 4.0f) + trans2 + offset;

	float c = cos(rotAngle);
	float s = sin(rotAngle);
	float3 pRot = float3(
		c * pLocal.x - s * pLocal.y,
		s * pLocal.x + c * pLocal.y,
		pLocal.z
	);

	float aspect = FX_Height / max(FX_Width, 1.0f);
	float4 clipPos = float4(
		pRot.x * aspect * 1.5f,
		pRot.y * 1.5f,
		pRot.z * 1.5f,
		1.0f
	);

	clipPos.z = 0.5f * (clipPos.z + clipPos.w);

	return clipPos;
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	uint vid = logicalIndex;
	uint circleId = vid / 36u;
	uint groupId = circleId / 12u;
	uint cgId = circleId % 12u;

	float numCircles = max(floor(vertexCount / 36.0f), 1.0f);
	float numGroups = max(floor(numCircles / 12.0f), 1.0f);
	float gv = (float)groupId / numGroups;
	float cgv = (float)cgId / 12.0f;

	float2 soundUV = float2(lerp(0.5f, 0.2f, gv), cgv * 0.05f);
	float4 sndSample = sound.SampleLevel(soundSampler, soundUV, 0.0f);
	float snd = max(sndSample.r, sndSample.a);

	float pump = step(0.45f, snd);
	float hue = 1.0f - (float)cgId * 1.05f + pump * 0.7f;
	float sat = fmod((float)cgId, 2.0f) + pump;
	float val = 1.0f - fmod((float)cgId + 1.0f, 7.0f);

	float3 rgb = va_hsv2rgb(float3(hue, sat, val));
	rgb = lerp(rgb, float3(1.0f, 0.0f, 0.0f), pump);

	return float4(rgb, 0.95f);
}
)";


/* WOOZY: faithful SM5 conversion of the supplied VertexShaderArt GLSL. */
static const char* g_VertexArt_Woozy_Source = R"(
#define VA_PI 3.14159265358979323846f
#define VA_NUM_EDGE_POINTS_PER_CIRCLE 4.0f
#define VA_NUM_SUBDIVISIONS_PER_CIRCLE 4.0f
#define VA_NUM_POINTS_PER_DIVISION 24u
#define VA_NUM_POINTS_PER_CIRCLE 96u

float3 va_hsv2rgb(float3 c)
{
	c = float3(c.x, clamp(c.yz, 0.0f, 1.0f));
	float4 K = float4(1.0f, 2.0f / 3.0f, 1.0f / 3.0f, 3.0f);
	float3 p = abs(frac(c.xxx + K.xyz) * 6.0f - K.www);
	return c.z * lerp(K.xxx, clamp(p - K.xxx, 0.0f, 1.0f), c.y);
}

void va_getCirclePoint(uint pointId, float circleId, float inner, float startVal, float endVal, float t, out float3 pos, out float3 uvf)
{
	uint iid = pointId;
	uint edgeId = iid % VA_NUM_POINTS_PER_DIVISION;
	uint ux = (edgeId / 6u) + (edgeId % 2u);
	uint vy = ((iid / 2u) + (iid / 3u)) % 2u;
	uint sub = iid / VA_NUM_POINTS_PER_DIVISION;

	float subV = (float)sub / (VA_NUM_SUBDIVISIONS_PER_CIRCLE - 1.0f);
	float level = subV + (float)vy / (VA_NUM_SUBDIVISIONS_PER_CIRCLE - 1.0f);
	float u = (float)ux / VA_NUM_EDGE_POINTS_PER_CIRCLE;
	float v = 1.0f;

	float a = lerp(startVal, endVal, u) * VA_PI * 2.0f;
	a += (1.0f / VA_NUM_EDGE_POINTS_PER_CIRCLE) * VA_PI * 2.0f * 20.0f + t * 0.01f + sin(t * 0.3f + circleId * 0.1f);

	float s = sin(a);
	float c = cos(a);
	float x = c * v;
	float y = s * v;
	float z = lerp(inner, 1.0f, level);

	pos = float3(x, y, z);
	uvf = float3((float)(edgeId / 6u) / VA_NUM_EDGE_POINTS_PER_CIRCLE, subV, (float)(iid / 6u));
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	uint vid = logicalIndex;
	uint pointId = vid % VA_NUM_POINTS_PER_CIRCLE;
	float circleId = floor((float)vid / (float)VA_NUM_POINTS_PER_CIRCLE);

	float inner = 0.5f;
	float3 pos, uvf;
	va_getCirclePoint(pointId, circleId, inner, 0.0f, 1.0f, t, pos, uvf);

	float3 offset = float3(0.0f, 0.0f, circleId);
	float3 worldPos = pos + offset;

	// View-space transformation matching cameraLookAt(eye=(0,0,-0.01), target=(0,0,0), up=(0,1,0))
	float3 camPos = float3(-worldPos.x, worldPos.y, -worldPos.z - 0.01f);

	// Perspective projection setup (65 deg FOV)
	float aspect = FX_Width / max(FX_Height, 1.0f);
	float f = 1.0f / tan(65.0f * (VA_PI / 180.0f) * 0.5f);
	float zNear = 0.1f;
	float zFar = 100.0f;
	float rangeInv = 1.0f / (zNear - zFar);

	float4 clipPos;
	clipPos.x = (f / aspect) * camPos.x;
	clipPos.y = f * camPos.y;
	clipPos.z = camPos.z * (zNear + zFar) * rangeInv + (2.0f * zNear * zFar * rangeInv);
	clipPos.w = -camPos.z;

	// Convert WebGL clip space Z [-w, +w] to DirectX 11 clip space Z [0, +w]
	clipPos.z = 0.5f * (clipPos.z + clipPos.w);

	return clipPos;
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	uint vid = logicalIndex;
	uint pointId = vid % VA_NUM_POINTS_PER_CIRCLE;
	float circleId = floor((float)vid / (float)VA_NUM_POINTS_PER_CIRCLE);
	float numCircles = max(floor(vertexCount / (float)VA_NUM_POINTS_PER_CIRCLE), 1.0f);
	float cu = circleId / numCircles;

	float uvf_z = (float)(pointId / 6u);
	float hue = t * 0.01f + cu * 0.1f;
	float3 rgb = va_hsv2rgb(float3(hue, 1.0f, 1.0f));

	float4 col = lerp(float4(rgb, 1.0f), float4(1.0f, 1.0f, 1.0f, 1.0f), fmod(uvf_z, 2.0f));
	col.a = 1.0f;
	col.rgb *= col.a;

	return col;
}
)";


/* g_VertexArt_EQBlocks_Source: Block Graphic EQ with Mid-Damping & Dynamic Peak Auto-Scaling */
static const char* g_VertexArt_EQBlocks_Source = R"(
#define VA_PI 3.14159265358979323846f
#define EQ_BANDS 32
#define EQ_MAX_HEIGHT 24
#define VERTS_PER_QUAD 6
#define VERTS_PER_BLOCK 12 // 6 verts for outer border quad + 6 verts for inner black fill quad

// Uniform CCW quad vertex offsets
static const float2 QUAD_OFFSETS[6] = {
	float2(-0.5f, -0.5f), // Bottom-Left
	float2( 0.5f, -0.5f), // Bottom-Right
	float2(-0.5f,  0.5f), // Top-Left

	float2( 0.5f, -0.5f), // Bottom-Right
	float2( 0.5f,  0.5f), // Top-Right
	float2(-0.5f,  0.5f)  // Top-Left
};

// 5-point border color gradient: Dark Green -> Light Green -> Yellow -> Orange -> Red
float3 va_get_eq_border_color(float h)
{
	float3 darkGreen  = float3(0.0f, 0.35f, 0.05f);
	float3 lightGreen = float3(0.2f, 0.85f, 0.10f);
	float3 yellow     = float3(1.0f, 0.90f, 0.00f);
	float3 orange     = float3(1.0f, 0.45f, 0.00f);
	float3 red        = float3(1.0f, 0.05f, 0.00f);

	if (h < 0.25f)
	{
		return lerp(darkGreen, lightGreen, h * 4.0f);
	}
	else if (h < 0.50f)
	{
		return lerp(lightGreen, yellow, (h - 0.25f) * 4.0f);
	}
	else if (h < 0.75f)
	{
		return lerp(yellow, orange, (h - 0.50f) * 4.0f);
	}
	else
	{
		return lerp(orange, red, (h - 0.75f) * 4.0f);
	}
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	uint blockIndex = logicalIndex / VERTS_PER_BLOCK;
	uint vertInBlock = logicalIndex % VERTS_PER_BLOCK;
	uint quadType = vertInBlock / VERTS_PER_QUAD; // 0 = Outer Border, 1 = Inner Black Fill
	uint vertInQuad = vertInBlock % VERTS_PER_QUAD;

	uint bandX = blockIndex / EQ_MAX_HEIGHT;
	uint blockY = blockIndex % EQ_MAX_HEIGHT;

	uint totalBlocks = EQ_BANDS * EQ_MAX_HEIGHT;
	if (blockIndex >= totalBlocks)
	{
		return float4(0.0f, 0.0f, 2.0f, 0.0f); // Clip out-of-bounds vertices
	}

	// 1. Multi-point spectrum peak sampling (for per-frame auto-gain)
	float p0 = sound.SampleLevel(soundSampler, float2(0.03f, 0.0f), 0.0f);
	float p1 = sound.SampleLevel(soundSampler, float2(0.08f, 0.0f), 0.0f);
	float p2 = sound.SampleLevel(soundSampler, float2(0.15f, 0.0f), 0.0f);
	float p3 = sound.SampleLevel(soundSampler, float2(0.22f, 0.0f), 0.0f);
	float p4 = sound.SampleLevel(soundSampler, float2(0.30f, 0.0f), 0.0f);
	float p5 = sound.SampleLevel(soundSampler, float2(0.38f, 0.0f), 0.0f);
	float p6 = sound.SampleLevel(soundSampler, float2(0.45f, 0.0f), 0.0f);

	float peakMid  = max(max(p2, p3), p4);
	float peakExt  = max(max(p0, p1), max(p5, p6));
	float frameMax = max(max(peakMid * 0.65f, peakExt), 0.05f);

	// 2. Linear UV frequency mapping (skipping band 0 DC offset)
	float bandRatio = (float)bandX / (float)(EQ_BANDS - 1);
	float u = lerp(0.03f, 0.46f, bandRatio);

	float rawSnd = sound.SampleLevel(soundSampler, float2(u, 0.0f), 0.0f);

	// 3. Center-Band Damping Notch & Treble Compensation
	// Reduces energy in center bands (where vocal/snare power accumulates) by ~42%
	float midDist = (bandRatio - 0.45f) * 3.2f;
	float midDamp = 1.0f - 0.42f * exp(-midDist * midDist);
	float trebleBoost = 1.0f + bandRatio * 0.55f;

	float weightedSnd = rawSnd * midDamp * trebleBoost;

	// 4. Dynamic Auto-Gain Normalization (headroom ceiling prevents 100% saturation)
	float normVal = saturate(weightedSnd / (frameMax * 1.15f));

	// 5. Soft contrast curve for punchy movement
	float audioVal = pow(normVal, 1.4f);

	float activeHeight = audioVal * (float)EQ_MAX_HEIGHT;

	// Hide blocks above active meter level
	if ((float)blockY >= activeHeight)
	{
		return float4(0.0f, 0.0f, 2.0f, 0.0f);
	}

	// Grid layout metrics (+50% wider block grid)
	float aspect = FX_Width / max(FX_Height, 1.0f);
	float gridWidth = 2.65f;
	float gridHeight = 1.40f;

	float blockW = (gridWidth / (float)EQ_BANDS) * 0.91f;
	float blockH = (gridHeight / (float)EQ_MAX_HEIGHT) * 0.80f;

	// Calculate quad sizes: outer border vs inner black fill
	float2 quadSize;
	if (quadType == 0)
	{
		quadSize = float2(blockW, blockH); // Outer quad (border frame)
	}
	else
	{
		// Inner quad inset to expose colored border ring
		quadSize = float2(max(blockW - 0.010f, blockW * 0.76f), max(blockH - 0.007f, blockH * 0.68f));
	}

	float2 quadPos = QUAD_OFFSETS[vertInQuad] * quadSize;

	// Calculate block center position centered on screen
	float posX = (-gridWidth * 0.5f) + ((float)bandX + 0.5f) * (gridWidth / (float)EQ_BANDS);
	float posY = (-gridHeight * 0.5f) + ((float)blockY + 0.5f) * (gridHeight / (float)EQ_MAX_HEIGHT);

	float2 finalPos = float2(posX, posY) + quadPos;
	finalPos.x /= aspect;

	// Inner black fill (quadType 1) rendered in front of outer border (quadType 0)
	float zOffset = (quadType == 1) ? 0.0f : 0.1f;

	return float4(finalPos, zOffset, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	uint blockIndex = logicalIndex / VERTS_PER_BLOCK;
	uint vertInBlock = logicalIndex % VERTS_PER_BLOCK;
	uint quadType = vertInBlock / VERTS_PER_QUAD; // 0 = Outer Border, 1 = Inner Black Fill

	uint blockY = blockIndex % EQ_MAX_HEIGHT;
	float heightFactor = (float)blockY / (float)(EQ_MAX_HEIGHT - 1);

	// Quad 0 = Border color based on height level (Dark Green -> Light Green -> Yellow -> Orange -> Red)
	// Quad 1 = Pure solid black fill
	float3 borderCol = va_get_eq_border_color(heightFactor);
	float3 fillCol   = float3(0.0f, 0.0f, 0.0f);

	float3 finalColor = (quadType == 0) ? borderCol : fillCol;

	return float4(finalColor, 1.0f);
}
)";

/* g_VertexArt_PolygonsAndPikachus_Source: Polygons and Pikachus by jshrake */
static const char* g_VertexArt_PolygonsAndPikachus_Source = R"(
#define VA_PI 3.14159265358979323846f
#define MAX_N 7.0f
#define ZOOM 0.8f
#define SPRITE_MIN_SCALE 0.005f
#define SPRITE_MAX_SCALE 0.05f

float va_hash(float n)
{
	return frac(sin(n) * 1e4f);
}

float va_mod(float x, float y)
{
	return x - y * floor(x / y);
}

float2 va_rot(float2 p, float a)
{
	float s = sin(a);
	float c = cos(a);
	return float2(p.x * c - p.y * s, p.x * s + p.y * c);
}

float3 va_hsv2rgb(float3 c)
{
	c.yz = clamp(c.yz, 0.0f, 1.0f);
	float4 K = float4(1.0f, 2.0f / 3.0f, 1.0f / 3.0f, 3.0f);
	float3 p = abs(frac(c.xxx + K.xyz) * 6.0f - K.www);
	return c.z * lerp(K.xxx, clamp(p - K.xxx, 0.0f, 1.0f), c.y);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	float points_per_shape = 200.0f;
	float point_id = (float)logicalIndex;
	float shape_id = floor(point_id / points_per_shape);
	float point_pct = (point_id / points_per_shape) - shape_id;

	#define S(o) va_hash(shape_id + (o))

	// Shape animation parameters
	float shape_rot = 2.0f * VA_PI * S(2.1f);
	float shape_speed = 0.2f * S(5.222f) + 0.001f;
	float shape_rot_speed = 1.0f * (S(16.3133f) - 0.5f);

	// Parametric equation of a polygon
	float n = floor((MAX_N - 3.0f) * S(7.22125f) + 3.0f);
	float theta = va_mod(2.0f * VA_PI * point_pct, 2.0f * VA_PI);
	float r = cos(VA_PI / n) / max(cos(va_mod(theta, 2.0f * VA_PI / n) - VA_PI / n), 0.0001f);
	float x = r * cos(theta);
	float y = r * sin(theta);

	// Audio reactivity
	float s = sound.SampleLevel(soundSampler, float2(S(3042.33f) * 0.1f, 0.0f), 0.0f);
	s = smoothstep(0.6f, 1.0f, s);

	// Apply transformations
	float2 xy = va_rot(float2(x, y), 0.5f * VA_PI + shape_rot_speed * t);
	xy *= ((s * SPRITE_MAX_SCALE - SPRITE_MIN_SCALE) * S(78.01f) + SPRITE_MIN_SCALE);

	float aspect = FX_Width / max(FX_Height, 1.0f);
	xy.y *= aspect;
	xy.x += 1.0f * (2.0f * S(3.311222f) - 1.0f);
	xy.y -= 1.0f * S(439.11035f) + shape_speed * t;
	xy.y = va_mod(xy.y + 1.0f, 2.0f) - 1.0f;

	#undef S

	return float4(xy / ZOOM, 0.0f, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	float points_per_shape = 200.0f;
	float point_id = (float)logicalIndex;
	float shape_id = floor(point_id / points_per_shape);

	#define S_COL(o) va_hash(shape_id + (o))

	float3 rgb = va_hsv2rgb(float3(0.1f + 0.05f * S_COL(452.011f), 1.0f, 1.0f));

	#undef S_COL

	return float4(rgb, 1.0f);
}
)";

/* g_VertexArt_DottoChouhoukei_Source: dotto-chouhoukei by gman */
static const char* g_VertexArt_DottoChouhoukei_Source = R"(
#define VA_PI 3.14159265358979323846f

float va_mod(float x, float y)
{
	return x - y * floor(x / y);
}

float3 va_hsv2rgb(float3 c)
{
	c.yz = clamp(c.yz, 0.0f, 1.0f);
	float4 K = float4(1.0f, 2.0f / 3.0f, 1.0f / 3.0f, 3.0f);
	float3 p = abs(frac(c.xxx + K.xyz) * 6.0f - K.www);
	return c.z * lerp(K.xxx, clamp(p - K.xxx, 0.0f, 1.0f), c.y);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	float vId = (float)logicalIndex;

	float deep = floor(pow(vertexCount, 0.33333f));
	float down = floor(deep);
	float across = floor(vertexCount / (down * deep));

	if (vId >= across * down * deep)
	{
		return float4(0.0f, 0.0f, 2.0f, 0.0f); // Clip out-of-bounds vertices
	}

	float cx = va_mod(vId, across);
	float cy = va_mod(floor(vId / across), down);
	float cz = floor(vId / (across * down));

	float cu = cx / max(across - 1.0f, 1.0f);
	float cv = cy / max(down - 1.0f, 1.0f);
	float cw = cz / max(deep - 1.0f, 1.0f);

	float ca = cu * 2.0f - 1.0f;
	float cd = cv * 2.0f - 1.0f;
	float ce = cw * 2.0f - 1.0f;

	float3 worldPos = float3(ca, ce, cd) * 2.0f;

	// Camera setup & view matrix
	float tm = t * 0.1f;
	float rad = 2.0f;
	float3 eye = float3(cos(tm) * rad, sin(tm * 0.9f) * rad * 1.1f, sin(tm) * rad);
	float3 target = float3(0.0f, 0.0f, 0.0f);
	float3 up = float3(0.0f, 1.0f, 0.0f);

	float3 zAxis = normalize(eye - target);
	float3 xAxis = normalize(cross(up, zAxis));
	float3 yAxis = cross(zAxis, xAxis);

	float3 pRel = worldPos - eye;
	float3 pEye = float3(dot(pRel, xAxis), dot(pRel, yAxis), dot(pRel, zAxis));

	// Perspective projection matrix setup (60 deg FOV)
	float aspect = FX_Width / max(FX_Height, 1.0f);
	float fov = 1.04719755f;
	float f = 1.0f / tan(fov * 0.5f);
	float zNear = 0.1f;
	float zFar = 1000.0f;
	float rangeInv = 1.0f / (zNear - zFar);

	float xClip = (f / aspect) * pEye.x;
	float yClip = f * pEye.y;
	float zClip = pEye.z * (zNear + zFar) * rangeInv + 2.0f * zNear * zFar * rangeInv;
	float wClip = -pEye.z;

	return float4(xClip, yClip, zClip, wClip);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	float3 rgb = va_hsv2rgb(float3(1.1f, 1.0f, 1.0f));
	return float4(rgb, 1.0f);
}
)";

static const char* g_VertexArt_Eyeballs_Source = R"(
#define VA_PI 3.14159265358979323846f
#define TRIS_PER_CIRCLE 24.0f
#define VERTS_PER_CIRCLE (TRIS_PER_CIRCLE * 3.0f)
#define VERTS_PER_EYE (VERTS_PER_CIRCLE * 2.0f) // Outer Sclera + Inner Pupil

float va_mod(float x, float y) { return x - y * floor(x / y); }

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float vid = (float)logicalIndex;
    
    // Identify eye index and layer (0 = Outer Sclera, 1 = Inner Pupil)
    float eyeIndex = floor(vid / VERTS_PER_EYE);
    float vertInEye = va_mod(vid, VERTS_PER_EYE);
    float isInner = step(VERTS_PER_CIRCLE, vertInEye);
    float vertInCircle = va_mod(vertInEye, VERTS_PER_CIRCLE);
    
    // Triangle fan corner calculation
    float triIdx = floor(vertInCircle / 3.0f);
    float corner = va_mod(vertInCircle, 3.0f);
    
    float2 localPos = float2(0.0f, 0.0f);
    if (corner == 1.0f) {
        float a = (triIdx / TRIS_PER_CIRCLE) * 2.0f * VA_PI;
        localPos = float2(cos(a), sin(a));
    } else if (corner == 2.0f) {
        float a = ((triIdx + 1.0f) / TRIS_PER_CIRCLE) * 2.0f * VA_PI;
        localPos = float2(cos(a), sin(a));
    }
    
    // ----------------------------------------------------
    // Sound Reactivity: Dynamic shrinking & expansion
    // ----------------------------------------------------
    float eyeU = frac(eyeIndex * 0.031f);
    float fftBass = sound.SampleLevel(soundSampler, float2(eyeU * 0.25f, 0.0f), 0.0f).r;
    float fftMid  = sound.SampleLevel(soundSampler, float2(0.3f + eyeU * 0.4f, 0.0f), 0.0f).r;
    
    float sndBass = saturate(max(fftBass * 1.8f, FX_AudioLevel));
    float sndMid  = saturate(max(fftMid * 1.8f, FX_AudioLevel));
    if (FX_params_on > 0.5f) {
        sndBass = pow(sndBass, lerp(0.5f, 3.0f, FX_param4));
        sndMid  = pow(sndMid,  lerp(0.5f, 3.0f, FX_param4));
    }

    // Shrinks small (0.015) on silence, expands large (0.075) on beats
    float outerRadius = lerp(0.015f, 0.5f, pow(sndBass, 1.5f));
    float innerRadius = outerRadius * lerp(0.25f, 0.70f, pow(sndMid, 1.2f));
    
    float currentRadius = lerp(outerRadius, innerRadius, isInner);
    localPos *= currentRadius;
    
    // ----------------------------------------------------
    // Grid Layout: Increased row density (14 items per row)
    // ----------------------------------------------------
    float itemsPerRow = 2.0f;
    float rowIdx = floor(eyeIndex / itemsPerRow);
    float itemInRow = va_mod(eyeIndex, itemsPerRow);
    
    // Vertical Scrolling
    float vSpeed = (FX_params_on > 0.5f) ? lerp(0.02f, 0.5f, FX_param5) : 0.12f;
    float rowY = va_mod((rowIdx + t * vSpeed) * 0.18f, 2.2f) - 1.1f;
    
    // Left-to-Right Horizontal Movement (Alternating row drift + sine wobble)
    float dir = (va_mod(rowIdx, 2.0f) > 0.5f) ? 1.0f : -1.0f;
    float hSpeed = 0.2f * dir;
    float xSlide = t * hSpeed;
    float xWobble = sin(t * 1.5f + rowIdx * 0.8f) * 0.08f;
    
    float cellWidth = 2.0f / itemsPerRow;
    float posX = va_mod((itemInRow + 0.5f) * cellWidth + xSlide + xWobble + 1.0f, 2.2f) - 1.1f;
    
    // ----------------------------------------------------
    // Aspect Ratio Fix: Scale local X by (Height / Width)
    // ----------------------------------------------------
    float aspect = FX_Width / max(FX_Height, 1.0f);
    float2 finalPos = float2(posX + localPos.x / aspect, rowY + localPos.y);
    
    // Pupil rendered slightly forward along Z to prevent depth fighting
    float zDepth = lerp(0.02f, 0.01f, isInner);
    return float4(finalPos, zDepth, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float vid = (float)logicalIndex;
    float vertInEye = va_mod(vid, VERTS_PER_EYE);
    float isInner = step(VERTS_PER_CIRCLE, vertInEye);
    
    if (isInner > 0.5f) {
        // Solid Pitch-Black Pupil (0.004 ensures it avoids Black Reveal pass-through)
        return float4(0.000f, 0.000f, 0.000f, 1.0f);
    } else {
        // Pure White Sclera
        return float4(1.0f, 1.0f, 1.0f, 1.0f);
    }
}
)";

static const char* g_VertexArt_Eyeballs_Source2 = R"(
#define VA_PI 3.14159265358979323846f
#define TRIS_PER_CIRCLE 24.0f
#define VERTS_PER_CIRCLE (TRIS_PER_CIRCLE * 3.0f)
#define VERTS_PER_EYE (VERTS_PER_CIRCLE * 2.0f) // Outer Sclera + Inner Pupil

float va_mod(float x, float y) 
	{ return x - y * floor(x / y); }
float va_hash(float p) 
	{ return frac(sin(p * 12.9898f) * 43758.5453f); }

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float vid = (float)logicalIndex;
    
    // Identify eye index and layer (0 = Outer Sclera, 1 = Inner Pupil)
    float eyeIndex = floor(vid / VERTS_PER_EYE);
    float vertInEye = va_mod(vid, VERTS_PER_EYE);
    float isInner = step(VERTS_PER_CIRCLE, vertInEye);
    float vertInCircle = va_mod(vertInEye, VERTS_PER_CIRCLE);
    
    // Triangle fan corner calculation
    float triIdx = floor(vertInCircle / 3.0f);
    float corner = va_mod(vertInCircle, 3.0f);
    
    float2 localPos = float2(0.0f, 0.0f);
    if (corner == 1.0f) {
        float a = (triIdx / TRIS_PER_CIRCLE) * 2.0f * VA_PI;
        localPos = float2(cos(a), sin(a));
    } else if (corner == 2.0f) {
        float a = ((triIdx + 1.0f) / TRIS_PER_CIRCLE) * 2.0f * VA_PI;
        localPos = float2(cos(a), sin(a));
    }
    
    // ------------------------------------------------------------------
    // Audio Reactivity
    // ------------------------------------------------------------------
    float eyeU = frac(eyeIndex * 0.041f);
    float rawBass = sound.SampleLevel(soundSampler, float2(eyeU * 0.28f + 0.02f, 0.0f), 0.0f).r;
    float rawAudio = max(rawBass * 1.3f, FX_AudioLevel);
    
    float beatPulse = saturate((rawAudio - 0.7f) / 0.25f);
    beatPulse = pow(beatPulse, 2.2f);
    
    if (FX_params_on > 0.5f) {
        beatPulse = pow(beatPulse, lerp(0.5f, 3.0f, FX_param4));
    }

    float outerRadius = lerp(0.040f, 0.150f, beatPulse);
    float innerRadius = outerRadius * lerp(0.30f, 0.55f, beatPulse);
    
    // ------------------------------------------------------------------
    // Pupil Motion: Wanders inside sclera with a strict 5-pixel margin
    // ------------------------------------------------------------------
    float2 lookOffset = float2(0.0f, 0.0f);
    if (isInner > 0.5f) {
        float timeLook = t * 1.6f + eyeIndex * 13.37f;
        float2 rawLook = float2(
            sin(timeLook * 0.9f) + cos(timeLook * 1.4f),
            cos(timeLook * 1.1f) + sin(timeLook * 0.7f)
        ) * 0.5f;

        float margin5px = 10.0f / max(FX_Height, 1.0f);
        float maxOffset = max(0.001f, outerRadius - innerRadius - margin5px);
        
        float lookLen = length(rawLook);
        if (lookLen > 0.001f) {
            lookOffset = (rawLook / lookLen) * min(lookLen, maxOffset);
        }
    }

    float currentRadius = lerp(outerRadius, innerRadius, isInner);
    localPos = localPos * currentRadius + lookOffset;
    
    // ------------------------------------------------------------------
    // Layout: Brick-staggered rows & per-row offset (breaks column lines)
    // ------------------------------------------------------------------
    float itemsPerRow = 2.0f;
    float rowIdx = floor(eyeIndex / itemsPerRow);
    float itemInRow = va_mod(eyeIndex, itemsPerRow);
    
    // Vertical Scrolling
    float vSpeed = (FX_params_on > 0.5f) ? lerp(0.02f, 0.5f, FX_param5) : 0.12f;
    float rowY = va_mod((rowIdx + t * vSpeed) * 0.7f, 2.4f) - 1.2f;
    
    // Stagger odd rows by half cell width + unique per-row hash offset to destroy rigid columns
    float cellWidth = 2.0f / itemsPerRow;
    float rowStagger = (va_mod(rowIdx, 2.0f) > 0.5f) ? (cellWidth * 0.5f) : 0.0f;
    float rowRandomShift = va_hash(rowIdx) * cellWidth * 0.7f;
    
    // Horizontal drift & sway
    float dir = (va_mod(rowIdx, 2.0f) > 0.5f) ? 1.0f : -1.0f;
    float xSlide = t * 0.18f * dir;
    float xWobble = sin(t * 1.4f + rowIdx * 0.7f) * 0.06f;
    
    float posX = va_mod((itemInRow + 0.5f) * cellWidth + rowStagger + rowRandomShift + xSlide + xWobble + 2.0f, 2.4f) - 1.2f;
    
    // Aspect ratio correction
    float aspect = FX_Width / max(FX_Height, 1.0f);
    float2 finalPos = float2(posX + localPos.x / aspect, rowY + localPos.y);
    
    float zDepth = lerp(0.02f, 0.01f, isInner);
    return float4(finalPos, zDepth, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float vid = (float)logicalIndex;
    float vertInEye = va_mod(vid, VERTS_PER_EYE);
    float isInner = step(VERTS_PER_CIRCLE, vertInEye);
    
    if (isInner > 0.5f) {
        // Pure black pupil (0,0,0,1) for FX_BlackReveal transparency
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    } else {
        // Vibrant green sclera
        return float4(0.1f, 0.95f, 0.2f, 1.0f);
    }
}
)";

static const char* g_VertexArt_InfiniteZoom_Source2 = R"(
#define VA_PI 3.14159265358979323846f
#define VA_K 1.323f

float2 va_rot2(float2 p, float a)
{
    float s = sin(a);
    float c = cos(a);
    return float2(p.x * s - p.y * c, p.x * c + p.y * s);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float totalQuads = floor(vertexCount / 6.0f);
    float aspect = FX_Width / max(FX_Height, 1.0f);
    
    float gridY = floor(sqrt(totalQuads / aspect));
    float gridX = floor(totalQuads / max(gridY, 1.0f));
    
    uint quadIdx = logicalIndex / 6u;
    uint vertIdx = logicalIndex % 6u;
    
    float qx = fmod((float)quadIdx, gridX);
    float qy = floor((float)quadIdx / gridX);
    
    float2 corner = float2(0.0f, 0.0f);
    if (vertIdx == 1u || vertIdx == 3u)      corner = float2(1.0f, 0.0f);
    else if (vertIdx == 2u || vertIdx == 5u) corner = float2(0.0f, 1.0f);
    else if (vertIdx == 4u)                  corner = float2(1.0f, 1.0f);
    
    float posX = ((qx + corner.x) / gridX) * 2.0f - 1.0f;
    float posY = ((qy + corner.y) / gridY) * 2.0f - 1.0f;
    
    return float4(posX, posY, 0.0f, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float totalQuads = floor(vertexCount / 6.0f);
    float aspect = FX_Width / max(FX_Height, 1.0f);
    
    float gridY = floor(sqrt(totalQuads / aspect));
    float gridX = floor(totalQuads / max(gridY, 1.0f));
    
    uint quadIdx = logicalIndex / 6u;
    uint vertIdx = logicalIndex % 6u;
    
    float qx = fmod((float)quadIdx, gridX);
    float qy = floor((float)quadIdx / gridX);
    
    float2 corner = float2(0.0f, 0.0f);
    if (vertIdx == 1u || vertIdx == 3u)      corner = float2(1.0f, 0.0f);
    else if (vertIdx == 2u || vertIdx == 5u) corner = float2(0.0f, 1.0f);
    else if (vertIdx == 4u)                  corner = float2(1.0f, 1.0f);
    
    float posX = ((qx + corner.x) / gridX) * 2.0f - 1.0f;
    float posY = ((qy + corner.y) / gridY) * 2.0f - 1.0f;
    
    float2 centered = float2(posX * FX_Width, posY * FX_Height);
    float2 uv = float2(posX * aspect, posY);
    
    // Logarithmic scale calculation
    float scale = 1.0f / pow(VA_K, frac(t / 3.0f) * 6.0f + 3.0f);
    uv *= scale;
    uv = va_rot2(uv, VA_PI * t / 6.0f);
    
    int stepCount = 0;
    float boundaryUVY = 0.0f;
    
    // 40-step rotation loop matching original GLSL geometry
    [unroll(40)]
    for (int i = 0; i < 40; i++) {
        uv = va_rot2(uv, VA_PI / 6.0f) * VA_K;
        if (uv.y > 1.0f) {
            stepCount = i;
            boundaryUVY = uv.y;
            break;
        }
    }
    
    scale *= pow(VA_K, (float)stepCount);
    
    // Smooth boundary ramp at uv.y = 1.0 to eliminate diagonal quad shearing
    float edgeRamp = (boundaryUVY - 1.0f) / scale * FX_Height / 3.0f;
    float grey = saturate(edgeRamp);
    
    if (stepCount % 2 == 1) {
        grey = 1.0f - grey;
    }
    
    // Center blend (20px radius)
    float len = dot(centered, centered);
    if (len < 400.0f) {
        grey = lerp(0.5f, grey, sqrt(len) / 20.0f);
    }
    
    grey = saturate(grey);
    
    // Yellow tint output
    return float4(grey, grey * 0.90f, 0.0f, 1.0f);
}
)";


static const char* g_VertexArt_RotatingCubes_Source = R"(
float va_mod(float x, float y)
{
    return x - y * floor(x / y);
}

float3 getCubeVertex(uint vertIdx)
{
    uint face = vertIdx / 6u;
    uint v    = vertIdx % 6u;
    
    // Standard quad UV coordinates [-0.5, 0.5]
    float2 uv = float2(-0.5f, -0.5f);
    if (v == 1u || v == 3u)      uv = float2( 0.5f, -0.5f);
    else if (v == 2u || v == 5u) uv = float2(-0.5f,  0.5f);
    else if (v == 4u)                  uv = float2( 0.5f,  0.5f);

    // Construct 3D unit cube coordinates for 6 faces
    if (face == 0u) return float3( uv.x,  uv.y,  0.5f); // Front
    if (face == 1u) return float3(-uv.x,  uv.y, -0.5f); // Back
    if (face == 2u) return float3( 0.5f,  uv.y, -uv.x); // Right
    if (face == 3u) return float3(-0.5f,  uv.y,  uv.x); // Left
    if (face == 4u) return float3( uv.x,  0.5f, -uv.y); // Top
    return float3(uv.x, -0.5f,  uv.y);                 // Bottom
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float aspect = FX_Width / max(FX_Height, 1.0f);
    
    // Fixed 6x4 grid of cubes (24 cubes total = 864 vertices)
    float gridX = 6.0f;
    float gridY = 4.0f;
    float totalCubes = gridX * gridY;
    
    uint cubeIdx = logicalIndex / 36u;
    uint vertIdx = logicalIndex % 36u;
    
    float qIdx = va_mod((float)cubeIdx, totalCubes);
    float qx = va_mod(qIdx, gridX);
    float qy = floor(qIdx / gridX);
    
    // Local 3D vertex position
    float3 p = getCubeVertex(vertIdx);
    
    // Smooth 3D rotation (Y and X axes)
    float ay = t * 1.5f + (qx + qy) * 0.2f;
    float ax = t * 1.0f + (qx - qy) * 0.2f;
    
    float cy = cos(ay), sy = sin(ay);
    float cx = cos(ax), sx = sin(ax);
    
    // Apply Y-axis rotation
    p = float3(cy * p.x + sy * p.z, p.y, -sy * p.x + cy * p.z);
    // Apply X-axis rotation
    p = float3(p.x, cx * p.y - sx * p.z, sx * p.y + cx * p.z);
    
    // Grid cell dimensions in NDC [-1, 1]
    float Dy = 2.0f / gridY;
    float Dx = Dy / aspect;
    
    // Grid cell centers
    float centerX = (qx - (gridX - 1.0f) * 0.5f) * Dx;
    float centerY = (qy - (gridY - 1.0f) * 0.5f) * Dy;
    
    // Orthographic projection: scale linearly without W-division
    float cubeScale = Dy * 0.35f;
    float posX = centerX + (p.x * cubeScale / aspect);
    float posY = centerY + (p.y * cubeScale);
    
    // Pure 2D NDC output (W = 1.0 prevents perspective sub-pixel distortion)
    return float4(posX, posY, 0.0f, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint faceIdx = (logicalIndex % 36u) / 6u;
    
    // Flat solid shades per cube face (no lit gradients)
    float3 faceColors[6] = {
        float3(1.0f, 0.85f, 0.0f), // Front: Bright Yellow
        float3(0.7f, 0.55f, 0.0f), // Back: Dark Yellow
        float3(0.9f, 0.75f, 0.0f), // Right: Light-Medium Yellow
        float3(0.8f, 0.65f, 0.0f), // Left: Medium Yellow
        float3(1.0f, 0.95f, 0.3f), // Top: Highlight Yellow
        float3(0.6f, 0.45f, 0.0f)  // Bottom: Shadow Yellow
    };
    
    return float4(faceColors[faceIdx], 1.0f);
}
)";

static const char* g_VertexArt_RollingTriangles_Source = R"(
#define VA_PI 3.14159265358979323846f

float va_mod(float x, float y)
{
    return x - y * floor(x / y);
}

float W_func(float a, float timeVal)
{
    float m = va_mod(a + timeVal, 2.0f);
    return 2.0f * cos((m - 1.0f) * 1.0471975512f); // 1.0471975512 ≈ pi / 3
}

float EvalT(float x, float y, float timeVal, float height)
{
    float angle = atan2(y, x);
    float w = W_func(-0.954929658f * angle, timeVal); // -0.954929658 ≈ -3 / pi
    float len = length(float2(x, y));
    return max(0.0f, 1.0f - len * w) * (height / 20.0f);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float totalQuads = floor(vertexCount / 6.0f);
    float aspect = FX_Width / max(FX_Height, 1.0f);
    
    float gridY = floor(sqrt(totalQuads / aspect));
    float gridX = floor(totalQuads / max(gridY, 1.0f));
    
    uint quadIdx = logicalIndex / 6u;
    uint vertIdx = logicalIndex % 6u;
    
    float qx = fmod((float)quadIdx, gridX);
    float qy = floor((float)quadIdx / gridX);
    
    float2 corner = float2(0.0f, 0.0f);
    if (vertIdx == 1u || vertIdx == 3u)      corner = float2(1.0f, 0.0f);
    else if (vertIdx == 2u || vertIdx == 5u) corner = float2(0.0f, 1.0f);
    else if (vertIdx == 4u)                  corner = float2(1.0f, 1.0f);
    
    float posX = ((qx + corner.x) / gridX) * 2.0f - 1.0f;
    float posY = ((qy + corner.y) / gridY) * 2.0f - 1.0f;
    
    return float4(posX, posY, 0.0f, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float totalQuads = floor(vertexCount / 6.0f);
    float aspect = FX_Width / max(FX_Height, 1.0f);
    
    float gridY = floor(sqrt(totalQuads / aspect));
    float gridX = floor(totalQuads / max(gridY, 1.0f));
    
    uint quadIdx = logicalIndex / 6u;
    uint vertIdx = logicalIndex % 6u;
    
    float qx = fmod((float)quadIdx, gridX);
    float qy = floor((float)quadIdx / gridX);
    
    float2 corner = float2(0.0f, 0.0f);
    if (vertIdx == 1u || vertIdx == 3u)      corner = float2(1.0f, 0.0f);
    else if (vertIdx == 2u || vertIdx == 5u) corner = float2(0.0f, 1.0f);
    else if (vertIdx == 4u)                  corner = float2(1.0f, 1.0f);
    
    float posX = ((qx + corner.x) / gridX) * 2.0f - 1.0f;
    float posY = ((qy + corner.y) / gridY) * 2.0f - 1.0f;
    
    float resY = max(FX_Height, 1.0f);
    float resX = max(FX_Width, 1.0f);
    
    // Wave state parameters evaluated across time
    float w0   = W_func(0.0f, t);
    float w_p5 = W_func(0.5f, t);
    float w_m5 = W_func(-0.5f, t);
    float w1   = W_func(1.0f, t);
    
    // Normalized screen coordinate mapping
    float2 U = 3.0f * abs(float2(posX * resX, posY * resY)) / resY - 0.5f * float2(w0, w_p5);
    
    float Y[3];
    Y[0] = U.y;
    Y[1] = w_m5 - U.y;
    Y[2] = w_m5 + w_p5 + U.y;
    
    float X[4];
    X[0] = U.x;
    X[1] = w1 - U.x;
    X[2] = -w1 - w0 + U.x;
    X[3] = 2.0f * w1 + w0 - U.x;
    
    float totalVal = 0.0f;
    
    [unroll]
    for (int j = 0; j < 3; j++) {
        [unroll]
        for (int i = 0; i < 4; i++) {
            totalVal += EvalT(X[i], Y[j], t, resY);
        }
    }
    
    float c = cos(totalVal);
    return float4(c, c, c, 1.0f);
}
)";

static const char* g_VertexArt_BlackYellowGrid_Source = R"(
#define VA_PI 3.14159265358979323846f

float va_mod(float x, float y)
{
    return x - y * floor(x / y);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float aspect = FX_Width / max(FX_Height, 1.0f);
    
    // Fixed 4 vertical rows; horizontal count scales dynamically with aspect ratio
    float gridY = 4.0f;
    float Dy = 2.0f / gridY; // 0.5 height per cell
    float Dx = Dy / aspect;  // Aspect-corrected width keeping 1:1 square ratio
    
    // Add 2 padding columns so diamonds bleed off left/right edges seamlessly
    float gridX = ceil(aspect * gridY) + 2.0f;
    float totalCells = gridX * gridY;
    
    uint quadIdx = logicalIndex / 6u;
    uint vertIdx = logicalIndex % 6u;
    
    float qIdx = va_mod((float)quadIdx, totalCells);
    float qx = va_mod(qIdx, gridX);
    float qy = floor(qIdx / gridX);
    
    // Standard quad UV coordinates centered at origin [-0.5, 0.5]
    float2 uv = float2(-0.5f, -0.5f);
    if (vertIdx == 1u || vertIdx == 3u)      uv = float2( 0.5f, -0.5f);
    else if (vertIdx == 2u || vertIdx == 5u) uv = float2(-0.5f,  0.5f);
    else if (vertIdx == 4u)                  uv = float2( 0.5f,  0.5f);
    
    // Animation timing: 1 second smooth 90-degree rotation + 1 second hold
    float cycle = floor(t / 2.0f);
    float tSub = va_mod(t, 2.0f);
    float phase = smoothstep(0.0f, 1.0f, clamp(tSub, 0.0f, 1.0f));
    float totalTurns = cycle + phase;
    
    // Base 45 deg angle (PI / 4) + accumulated 90 deg steps (PI / 2)
    float angle = (VA_PI * 0.25f) + totalTurns * (VA_PI * 0.5f);
    float ca = cos(angle), sa = sin(angle);
    float2 rotUV = float2(uv.x * ca - uv.y * sa, uv.x * sa + uv.y * ca);
    
    // Position diamond centers centered across screen width
    float centerX = (qx - (gridX - 1.0f) * 0.5f) * Dx;
    float centerY = -1.0f + (qy + 0.5f) * Dy;
    
    // Scaled by 1/sqrt(2) ~ 0.70710678 to fit cell extents during rotation
    float posX = centerX + rotUV.x * Dx * 0.70710678f;
    float posY = centerY + rotUV.y * Dy * 0.70710678f;
    
    return float4(posX, posY, 0.0f, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    // Vibrant yellow matching reference image
    return float4(1.0f, 0.835f, 0.0f, 1.0f);
}
)";

static const char* g_VertexArt_NegativeSpace_Source2 = R"(
#define VA_PI 3.14159265358979323846f

float va_mod(float x, float y)
{
    return x - y * floor(x / y);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float aspect = FX_Width / max(FX_Height, 1.0f);
    
    float gridY = 4.0f;
    float Dy = 2.0f / gridY; // 0.5 height per cell
    float Dx = Dy / aspect;  // Aspect-corrected width keeping 1:1 square ratio
    
    // Add 2 padding columns so shapes tile off screen edges seamlessly
    float gridX = ceil(aspect * gridY) + 2.0f;
    float totalCells = gridX * gridY;
    
    uint quadIdx = logicalIndex / 6u;
    uint vertIdx = logicalIndex % 6u;
    
    // 2-Layer rendering: Layer 0 = Yellow quads, Layer 1 = Black quads
    bool isBlackLayer = ((float)quadIdx >= totalCells);
    float rawCellIdx = isBlackLayer ? ((float)quadIdx - totalCells) : (float)quadIdx;
    
    float qx = va_mod(rawCellIdx, gridX);
    float qy = floor(rawCellIdx / gridX);
    
    float check = va_mod(qx + qy, 2.0f);
    
    // Layer filtering: collapse unused quad slots to zero area
    if (!isBlackLayer && check >= 1.0f) return float4(0.0f, 0.0f, 0.0f, 0.0f);
    if (isBlackLayer && check < 1.0f)   return float4(0.0f, 0.0f, 0.0f, 0.0f);
    
    // Staggered timing loop (4-second master cycle)
    float tCycle = va_mod(t, 4.0f);
    float fullCycles = floor(t / 4.0f);
    
    // Yellow rotation: rotates 45 deg during [0s-1s] and [2s-3s], holds during [1s-2s] and [3s-4s]
    float yP1 = smoothstep(0.0f, 1.0f, clamp(tCycle, 0.0f, 1.0f));
    float yP2 = smoothstep(0.0f, 1.0f, clamp(tCycle - 2.0f, 0.0f, 1.0f));
    float angleY = (fullCycles * 2.0f + yP1 + yP2) * (VA_PI * 0.25f);
    
    // Black negative space rotation: holds during [0s-1s] and [2s-3s], rotates 45 deg during [1s-2s] and [3s-4s]
    float bP1 = smoothstep(0.0f, 1.0f, clamp(tCycle - 1.0f, 0.0f, 1.0f));
    float bP2 = smoothstep(0.0f, 1.0f, clamp(tCycle - 3.0f, 0.0f, 1.0f));
    float angleB = (fullCycles * 2.0f + bP1 + bP2) * (VA_PI * 0.25f);
    
    float angle = isBlackLayer ? angleB : angleY;
    
    // Quad local UV coordinates centered at origin [-0.5, 0.5]
    float2 uv = float2(-0.5f, -0.5f);
    if (vertIdx == 1u || vertIdx == 3u)      uv = float2( 0.5f, -0.5f);
    else if (vertIdx == 2u || vertIdx == 5u) uv = float2(-0.5f,  0.5f);
    else if (vertIdx == 4u)                  uv = float2( 0.5f,  0.5f);
    
    // Apply local rotation
    float ca = cos(angle), sa = sin(angle);
    float2 rotUV = float2(uv.x * ca - uv.y * sa, uv.x * sa + uv.y * ca);
    
    // Position cell centers
    float centerX = (qx - (gridX - 1.0f) * 0.5f) * Dx;
    float centerY = -1.0f + (qy + 0.5f) * Dy;
    
    // Scaled to fit tip-to-tip contact when at 45 degrees
    float posX = centerX + rotUV.x * Dx * 0.70710678f;
    float posY = centerY + rotUV.y * Dy * 0.70710678f;
    
    return float4(posX, posY, 0.0f, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float aspect = FX_Width / max(FX_Height, 1.0f);
    float gridY = 4.0f;
    float gridX = ceil(aspect * gridY) + 2.0f;
    float totalCells = gridX * gridY;
    
    uint quadIdx = logicalIndex / 6u;
    bool isBlackLayer = ((float)quadIdx >= totalCells);
    
    if (isBlackLayer)
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f); // True black (#000000)
    }
    
    return float4(1.0f, 0.835f, 0.0f, 1.0f); // Vibrant yellow
}
)";


static const char* g_VertexArt_NegativeSpace_Source3 = R"(
#define VA_PI 3.14159265358979323846f

float va_mod(float x, float y)
{
    return x - y * floor(x / y);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float aspect = FX_Width / max(FX_Height, 1.0f);
    
    uint quadIdx = logicalIndex / 6u;
    uint vertIdx = logicalIndex % 6u;
    
    // Quad 0: Base Pink Background Layer (Z = 0.8)
    if (quadIdx == 0u)
    {
        float2 bgUV = float2(-1.0f, -1.0f);
        if (vertIdx == 1u || vertIdx == 3u)      bgUV = float2( 1.0f, -1.0f);
        else if (vertIdx == 2u || vertIdx == 5u) bgUV = float2(-1.0f,  1.0f);
        else if (vertIdx == 4u)                  bgUV = float2( 1.0f,  1.0f);
        
        return float4(bgUV, 0.8f, 1.0f);
    }
    
    // Grid parameters
    float gridY = 5.0f;
    float Dy = 2.0f / (gridY - 1.0f); // 0.5 height per cell stride
    float Dx = Dy / aspect;           // Aspect-corrected width keeping 1:1 ratio
    
    float gridX = ceil(aspect * (gridY - 1.0f)) + 3.0f;
    float totalCells = gridX * gridY;
    
    float rawQuad = (float)(quadIdx - 1u);
    bool isPinkLayer = (rawQuad >= totalCells);
    float cellIdx = isPinkLayer ? (rawQuad - totalCells) : rawQuad;
    
    if (cellIdx >= totalCells) return float4(0.0f, 0.0f, 0.0f, 0.0f);
    
    float qx = va_mod(cellIdx, gridX);
    float qy = floor(cellIdx / gridX);
    
    // Grid positioning
    float centerX = (qx - (gridX - 1.0f) * 0.5f) * Dx;
    float centerY = (qy - (gridY - 1.0f) * 0.5f) * Dy;
    
    // Black grid (Layer 1) is offset into the cell gaps
    if (!isPinkLayer)
    {
        centerX += 0.5f * Dx;
        centerY += 0.5f * Dy;
    }
    
    // 1-Second step animation phase timing
    float stepTime = 1.0f;
    float k = floor(t / stepTime);
    float subT = va_mod(t, stepTime);
    float smoothT = smoothstep(0.0f, 1.0f, subT);
    
    // Black quads rotate on EVEN steps (0, 2, 4...)
    float numBlackCompleted = floor((k + 1.0f) * 0.5f);
    float activeBlack       = (va_mod(k, 2.0f) < 0.5f) ? smoothT : 0.0f;
    float angleBlack        = (VA_PI * 0.25f) + (numBlackCompleted + activeBlack) * (VA_PI * 0.25f);
    
    // Pink quads rotate on ODD steps (1, 3, 5...)
    float numPinkCompleted  = floor(k * 0.5f);
    float activePink        = (va_mod(k, 2.0f) >= 0.5f) ? smoothT : 0.0f;
    float anglePink         = (VA_PI * 0.25f) + (numPinkCompleted + activePink) * (VA_PI * 0.25f);
    
    float angle = isPinkLayer ? anglePink : angleBlack;
    
    // Standard quad UV coordinates [-0.5, 0.5]
    float2 uv = float2(-0.5f, -0.5f);
    if (vertIdx == 1u || vertIdx == 3u)      uv = float2( 0.5f, -0.5f);
    else if (vertIdx == 2u || vertIdx == 5u) uv = float2(-0.5f,  0.5f);
    else if (vertIdx == 4u)                  uv = float2( 0.5f,  0.5f);
    
    float ca = cos(angle), sa = sin(angle);
    float2 rotUV = float2(uv.x * ca - uv.y * sa, uv.x * sa + uv.y * ca);
    
    // Sizing factor 1/sqrt(2) ~ 0.70710678 keeps 45-degree tips touching corner-to-corner
    float posX = centerX + rotUV.x * Dx * 0.70710678f;
    float posY = centerY + rotUV.y * Dy * 0.70710678f;
    
    // Depth ordering: Top = Pink Layer (Z=0.0), Middle = Black Layer (Z=0.4)
    float depthZ = isPinkLayer ? 0.0f : 0.4f;
    
    return float4(posX, posY, depthZ, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float aspect = FX_Width / max(FX_Height, 1.0f);
    float gridY = 5.0f;
    float gridX = ceil(aspect * (gridY - 1.0f)) + 3.0f;
    float totalCells = gridX * gridY;
    
    uint quadIdx = logicalIndex / 6u;
    
    float4 pink  = float4(1.0f, 0.467f, 0.878f, 1.0f); // Pink (#FF77E0)
    float4 black = float4(0.0f, 0.0f, 0.0f, 1.0f);    // True black (#000000)
    
    if (quadIdx == 0u) return pink; // Background is always pink
    
    float rawQuad = (float)(quadIdx - 1u);
    bool isPinkLayer = (rawQuad >= totalCells);
    
    // Constant colors per layer without color swapping
    return isPinkLayer ? pink : black;
}
)";

static const char* g_VertexArt_NegativeSpace_Source = R"(
#define VA_PI 3.14159265358979323846f

float va_mod(float x, float y)
{
    return x - y * floor(x / y);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float aspect = FX_Width / max(FX_Height, 1.0f);
    
    uint quadIdx = logicalIndex / 6u;
    uint vertIdx = logicalIndex % 6u;
    
    // Quad 0: Permanent Black Background Quad
    if (quadIdx == 0u)
    {
        float2 bgUV = float2(-1.0f, -1.0f);
        if (vertIdx == 1u || vertIdx == 3u)      bgUV = float2( 1.0f, -1.0f);
        else if (vertIdx == 2u || vertIdx == 5u) bgUV = float2(-1.0f,  1.0f);
        else if (vertIdx == 4u)                  bgUV = float2( 1.0f,  1.0f);
        
        return float4(bgUV, 0.5f, 1.0f);
    }
    
    // Grid Setup
    float gridY = 5.0f;
    float Dy = 2.0f / (gridY - 1.0f);
    float Dx = Dy / aspect;
    
    float gridX = ceil(aspect * (gridY - 1.0f)) + 4.0f;
    float totalCells = gridX * gridY;
    
    float cellIdx = va_mod((float)(quadIdx - 1u), totalCells);
    float qx = va_mod(cellIdx, gridX);
    float qy = floor(cellIdx / gridX);
    
    // 1 Second per 45-degree rotation phase
    float stepTime = 1.0f;
    float k = floor(t / stepTime);
    float subT = va_mod(t, stepTime);
    float smoothT = smoothstep(0.0f, 1.0f, subT);
    
    // Total continuous quad rotation angle
    float totalAngle = (k + smoothT) * (VA_PI * 0.25f);
    
    // Calculate center translation caused by revolving around black gap centers
    float kMod = va_mod(k, 8.0f);
    int numOddDone = (int)floor(kMod / 2.0f);
    
    float2 baseGap = float2(0.5f * Dx, 0.5f * Dy);
    float2 disp = float2(0.0f, 0.0f);
    float ca45 = cos(VA_PI * 0.25f), sa45 = sin(VA_PI * 0.25f);
    
    for (int m = 0; m < 4; ++m)
    {
        if (m < numOddDone)
        {
            float rotStepAngle = (float)m * (VA_PI * 0.5f);
            float caS = cos(rotStepAngle), saS = sin(rotStepAngle);
            float2 gRot = float2(baseGap.x * caS - baseGap.y * saS, baseGap.x * saS + baseGap.y * caS);
            float2 r45 = float2(gRot.x * ca45 - gRot.y * sa45, gRot.x * sa45 + gRot.y * ca45);
            disp += (gRot - r45);
        }
    }
    
    // Active revolution around gap center during odd steps
    if (va_mod(kMod, 2.0f) >= 0.5f)
    {
        float rotStepAngle = (float)numOddDone * (VA_PI * 0.5f);
        float caS = cos(rotStepAngle), saS = sin(rotStepAngle);
        float2 gRot = float2(baseGap.x * caS - baseGap.y * saS, baseGap.x * saS + baseGap.y * caS);
        
        float curAngle = smoothT * (VA_PI * 0.25f);
        float caC = cos(curAngle), saC = sin(curAngle);
        float2 rCur = float2(gRot.x * caC - gRot.y * saC, gRot.x * saC + gRot.y * caC);
        disp += (gRot - rCur);
    }
    
    // Grid Center Position
    float centerX = (qx - (gridX - 1.0f) * 0.5f) * Dx + disp.x;
    float centerY = (qy - (gridY - 1.0f) * 0.5f) * Dy + disp.y;
    
    // Quad local UV coordinates [-0.5, 0.5]
    float2 uv = float2(-0.5f, -0.5f);
    if (vertIdx == 1u || vertIdx == 3u)      uv = float2( 0.5f, -0.5f);
    else if (vertIdx == 2u || vertIdx == 5u) uv = float2(-0.5f,  0.5f);
    else if (vertIdx == 4u)                  uv = float2( 0.5f,  0.5f);
    
    float ca = cos(totalAngle), sa = sin(totalAngle);
    float2 rotUV = float2(uv.x * ca - uv.y * sa, uv.x * sa + uv.y * ca);
    
    // Tip-to-tip contact scale factor (1 / sqrt(2) ~ 0.70710678)
    float posX = centerX + rotUV.x * Dx * 0.70710678f;
    float posY = centerY + rotUV.y * Dy * 0.70710678f;
    
    return float4(posX, posY, 0.0f, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint quadIdx = logicalIndex / 6u;
    
    // Quad 0: Permanent Black Background
    if (quadIdx == 0u)
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }
    
    // All Foreground Quads: Permanent Pink (#FF77E0)
    return float4(1.0f, 0.467f, 0.878f, 1.0f);
}
)";


static const char* g_VertexArt_InfiniteZoom_Source = R"(
#define VA_PI 3.14159265358979323846f

float va_mod(float x, float y)
{
    return x - y * floor(x / y);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float aspect = FX_Width / max(FX_Height, 1.0f);
    
    uint triIdx  = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;
    
    // Zoom timing over a 2-step phase loop
    float zoomSpeed = 0.5f;
    float phase = va_mod(t * zoomSpeed, 2.0f);
    
    float growthFactor = 1.25f;        // Radial growth factor
    float baseScale    = 0.015f;       // Scale at origin
    float angleStep    = VA_PI / 3.0f; // 60-degree rotation step
    
    // Continuous step index along the spiral sequence
    float k = (float)triIdx * 2.0f + phase;
    
    // Perfectly proportioned local equilateral triangle vertices
    float2 localVerts[3];
    localVerts[0] = float2(-0.5f, -0.288675f);
    localVerts[1] = float2( 0.5f, -0.288675f);
    localVerts[2] = float2( 0.0f,  0.577350f);
    
    float2 localP = localVerts[vertIdx];
    
    // Evaluate spiral radius and angle for this step
    float radius = baseScale * pow(growthFactor, k);
    float angle  = k * angleStep;
    
    // Rigid rotation of the triangle shape
    float ca = cos(angle), sa = sin(angle);
    float2 rotP = float2(localP.x * ca - localP.y * sa, localP.x * sa + localP.y * ca);
    
    // Position along spiral path: Center origin + Rigidly transformed blade
    float2 spiralCenter = float2(cos(angle), sin(angle)) * radius * 1.5f;
    float2 pos = spiralCenter + rotP * radius;
    
    pos.x /= aspect;
    
    return float4(pos, 0.0f, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(1.0f, 0.878f, 0.0f, 1.0f); // Solid yellow (#FFE000)
}
)";


static const char* g_VertexArt_Equilateral_Spidron_Source = R"(
#define VA_PI 3.14159265358979323846f
#define VA_PHI 1.61803398875f

float va_mod(float x, float y)
{
    return x - y * floor(x / y);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float aspect = FX_Width / max(FX_Height, 1.0f);
    
    uint triIdx  = logicalIndex / 3u; // 0 = Center (White), 1..15 = Outer Spidron Layers
    uint vertIdx = logicalIndex % 3u;
    
    // 1-second animation cycle phase [0.0, 1.0)
    float subT = va_mod(t, 1.0f);
    float scale = 1.0f + (VA_PHI - 1.0f) * subT; // Grows continuously by Phi (1.618)
    
    // Base side lengths in NDC space
    float pxToNDC = 2.0f / max(FX_Height, 1.0f);
    float sRed = 10.0f * pxToNDC; // Center anchor (10px fixed)
    float hRed = sRed * 0.8660254f;
    
    // Center Triangle (k = 0, pointing UP, centered at origin)
    float yOffset = hRed / 3.0f;
    float2 rL = float2(-0.5f * sRed, -yOffset);
    float2 rR = float2( 0.5f * sRed, -yOffset);
    float2 rT = float2( 0.0f,        2.0f * yOffset);
    
    float2 p0 = float2(0.0f, 0.0f);
    float2 p1 = float2(0.0f, 0.0f);
    float2 p2 = float2(0.0f, 0.0f);
    
    if (triIdx == 0u)
    {
        p0 = rT; p1 = rR; p2 = rL;
    }
    else
    {
        // Fibonacci scale progression for 15 outer Spidron layers
        float baseSizes[15] = {
            10.0f   * pxToNDC * scale,
            16.0f   * pxToNDC * scale,
            26.0f   * pxToNDC * scale,
            42.0f   * pxToNDC * scale,
            68.0f   * pxToNDC * scale,
            110.0f  * pxToNDC * scale,
            178.0f  * pxToNDC * scale,
            288.0f  * pxToNDC * scale,
            466.0f  * pxToNDC * scale,
            754.0f  * pxToNDC * scale,
            1220.0f * pxToNDC * scale,
            1974.0f * pxToNDC * scale,
            3194.0f * pxToNDC * scale,
            5168.0f * pxToNDC * scale,
            8362.0f * pxToNDC * scale
        };
        
        float2 currAnchor = rL;
        
        for (uint i = 1u; i <= triIdx; ++i)
        {
            float side = baseSizes[i - 1u];
            float h = side * 0.8660254f;
            uint stepPattern = (i - 1u) % 3u;
            
            float2 v0 = float2(0.0f, 0.0f);
            float2 v1 = float2(0.0f, 0.0f);
            float2 v2 = float2(0.0f, 0.0f);
            
            if (stepPattern == 0u)
            {
                // Step 0: Anchored at Bottom Apex, Top edge centered
                v0 = currAnchor + float2( 0.5f * side, h);  // Top-Right
                v1 = currAnchor + float2(-0.5f * side, h);  // Top-Left
                v2 = currAnchor;                            // Bottom Apex
                currAnchor = v0;                             // Pass Top-Right corner
            }
            else if (stepPattern == 1u)
            {
                // Step 1: Anchored at Top-Left, Top edge extends RIGHT
                v0 = currAnchor;                            // Top-Left
                v1 = currAnchor + float2(side, 0.0f);       // Top-Right
                v2 = currAnchor + float2(0.5f * side, -h);  // Bottom Apex
                currAnchor = v2;                             // Pass Bottom Apex
            }
            else
            {
                // Step 2: Anchored at Top-Right, Top edge extends LEFT
                v0 = currAnchor;                            // Top-Right
                v1 = currAnchor + float2(-side, 0.0f);      // Top-Left
                v2 = currAnchor + float2(-0.5f * side, -h); // Bottom Apex
                currAnchor = v1;                             // Pass Top-Left corner
            }
            
            if (i == triIdx)
            {
                p0 = v0; p1 = v1; p2 = v2;
            }
        }
    }
    
    float2 localPos = (vertIdx == 0u) ? p0 : ((vertIdx == 1u) ? p1 : p2);
    
    // 120-degree clockwise rotation over 1 second
    float rotAngle = -subT * (VA_PI * 2.0f / 3.0f);
    
    float ca = cos(rotAngle), sa = sin(rotAngle);
    float2 rotPos = float2(localPos.x * ca - localPos.y * sa, localPos.x * sa + localPos.y * ca);
    
    rotPos.x /= aspect;
    
    return float4(rotPos, 0.0f, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    
    // Center triangle rendered solid white
    if (triIdx == 0u)
    {
        return float4(1.0f, 1.0f, 1.0f, 1.0f);
    }
    
    // High-contrast palette for the outer Spidron layers
    float4 palette[8] = {
        float4(1.0f, 0.878f, 0.0f, 1.0f), // Yellow
        float4(0.0f, 0.9f,   0.2f, 1.0f), // Green
        float4(0.0f, 0.4f,   1.0f, 1.0f), // Blue
        float4(1.0f, 0.5f,   0.0f, 1.0f), // Orange
        float4(0.65f, 0.0f,  0.9f, 1.0f), // Purple
        float4(0.0f, 0.85f,  0.9f, 1.0f), // Cyan
        float4(1.0f, 0.1f,   0.5f, 1.0f), // Pink
        float4(1.0f, 0.0f,   0.0f, 1.0f)  // Red
    };
    
    // Shift palette indices in reverse (-1 direction per cycle)
    uint cycleOffset = uint(floor(t));
    uint paletteIdx = (triIdx - 1u + 80000u - cycleOffset) % 8u;
    
    return palette[paletteIdx];
}
)";

static const char* g_VertexArt_Dumb_Snowflake_Source = R"(
#define VA_PI 3.14159265358979323846f

float va_mod(float x, float y)
{
    return x - y * floor(x / y);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float aspect = FX_Width / max(FX_Height, 1.0f);
    
    uint triIdx  = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;
    
    // 6-fold radial symmetry (6 sectors, 10 triangles per arm sector)
    uint sector = triIdx % 6u;
    uint element = triIdx / 6u;
    
    // Slow rotation & breathing pulse animation
    float rotAngle = t * 0.15f;
    float sectorAngle = float(sector) * (VA_PI / 3.0f) + rotAngle;
    float pulse = 1.0f + 0.04f * sin(t * 2.5f + float(element) * 0.4f);

    float2 p0 = float2(0.0f, 0.0f);
    float2 p1 = float2(0.0f, 0.0f);
    float2 p2 = float2(0.0f, 0.0f);

    // Geometry layout along each arm axis (X = distance out, Y = width)
    if (element == 0u)
    {
        // Hexagonal Center Core Wedge
        float a1 = -VA_PI / 6.0f;
        float a2 =  VA_PI / 6.0f;
        float r = 0.07f * pulse;
        p0 = float2(0.0f, 0.0f);
        p1 = float2(cos(a1), sin(a1)) * r;
        p2 = float2(cos(a2), sin(a2)) * r;
    }
    else if (element == 1u)
    {
        // Main Spine Arm (Lower Quad Tri 1)
        p0 = float2(0.07f, -0.010f) * pulse;
        p1 = float2(0.42f, -0.006f) * pulse;
        p2 = float2(0.07f,  0.010f) * pulse;
    }
    else if (element == 2u)
    {
        // Main Spine Arm (Upper Quad Tri 2)
        p0 = float2(0.07f,  0.010f) * pulse;
        p1 = float2(0.42f, -0.006f) * pulse;
        p2 = float2(0.42f,  0.006f) * pulse;
    }
    else if (element == 3u)
    {
        // Inner Side Branch (Left)
        p0 = float2(0.16f,  0.005f) * pulse;
        p1 = float2(0.28f,  0.110f) * pulse;
        p2 = float2(0.22f,  0.005f) * pulse;
    }
    else if (element == 4u)
    {
        // Inner Side Branch (Right)
        p0 = float2(0.16f, -0.005f) * pulse;
        p1 = float2(0.22f, -0.005f) * pulse;
        p2 = float2(0.28f, -0.110f) * pulse;
    }
    else if (element == 5u)
    {
        // Outer Side Branch (Left)
        p0 = float2(0.28f,  0.005f) * pulse;
        p1 = float2(0.40f,  0.130f) * pulse;
        p2 = float2(0.33f,  0.005f) * pulse;
    }
    else if (element == 6u)
    {
        // Outer Side Branch (Right)
        p0 = float2(0.28f, -0.005f) * pulse;
        p1 = float2(0.33f, -0.005f) * pulse;
        p2 = float2(0.40f, -0.130f) * pulse;
    }
    else if (element == 7u)
    {
        // Outer Crystal Tip Diamond
        p0 = float2(0.42f,  0.008f) * pulse;
        p1 = float2(0.52f,  0.000f) * pulse;
        p2 = float2(0.42f, -0.008f) * pulse;
    }
    else if (element == 8u)
    {
        // Secondary Feathering Tip (Left)
        p0 = float2(0.28f,  0.110f) * pulse;
        p1 = float2(0.33f,  0.160f) * pulse;
        p2 = float2(0.26f,  0.120f) * pulse;
    }
    else
    {
        // Secondary Feathering Tip (Right)
        p0 = float2(0.28f, -0.110f) * pulse;
        p1 = float2(0.26f, -0.120f) * pulse;
        p2 = float2(0.33f, -0.160f) * pulse;
    }

    // Select vertex coordinate
    float2 localPos = (vertIdx == 0u) ? p0 : ((vertIdx == 1u) ? p1 : p2);

    // Rotate into arm sector position
    float ca = cos(sectorAngle), sa = sin(sectorAngle);
    float2 rotPos = float2(localPos.x * ca - localPos.y * sa, localPos.x * sa + localPos.y * ca);

    rotPos.x /= aspect;
    return float4(rotPos, 0.0f, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx  = logicalIndex / 3u;
    uint element = triIdx / 6u;

    // Crystalline ice palette
    float4 cWhite  = float4(1.00f, 1.00f, 1.00f, 1.0f);
    float4 cCyan   = float4(0.35f, 0.85f, 1.00f, 1.0f);
    float4 cBlue   = float4(0.15f, 0.45f, 0.95f, 1.0f);
    float4 cViolet = float4(0.65f, 0.50f, 1.00f, 1.0f);

    float cycle = va_mod(t * 0.4f + float(element) * 0.12f, 1.0f);

    if (element == 0u)
    {
        return cWhite; // Solid white core
    }
    else if (element <= 2u)
    {
        return lerp(cWhite, cCyan, cycle);
    }
    else if (element <= 6u)
    {
        return lerp(cCyan, cBlue, cycle);
    }
    else
    {
        return lerp(cBlue, cViolet, cycle);
    }
}
)";

// ============================================================================
// POC vertex shader collection
// ============================================================================

static const char* g_VertexArt_POC_WaveField_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount - 1.0f, 1.0f);
    float x = u * 2.0f - 1.0f;

    float rows = max(floor(sqrt(vertexCount)), 2.0f);
    float col = fmod((float)logicalIndex, rows);
    float row = floor((float)logicalIndex / rows);
    float y = (col / (rows - 1.0f)) * 2.0f - 1.0f;

    float amp = (FX_params_on > 0.5f) ? lerp(0.02f, 0.35f, FX_param4) : 0.15f;
    float freq = (FX_params_on > 0.5f) ? lerp(1.0f, 12.0f, FX_param5) : 4.0f;

    float z = sin(x * freq + t * 2.0f) *
              cos(y * freq * 0.8f + t * 1.3f) * amp;

    return float4(x, y, z, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    return float4(hsv2rgb(float3(frac(u + t * 0.08f), 0.85f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_Ripple_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float a = u * 6.2831853f * 12.0f;

    float rings = max(floor(vertexCount / 12.0f), 2.0f);
    float r = frac((float)logicalIndex / rings);

    float wave = sin(r * 35.0f - t * 4.0f);
    float radius = r * 0.9f + wave * 0.035f;

    float aspect = FX_Height / max(FX_Width, 1.0f);

    return float4(
        cos(a) * radius,
        sin(a) * radius * aspect,
        wave * 0.15f,
        1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float hue = frac(u * 3.0f + t * 0.12f);
    return float4(hsv2rgb(float3(hue, 1, 1)), 1);
}
)";


static const char* g_VertexArt_POC_Lissajous_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount - 1.0f, 1.0f);
    float a = u * 6.2831853f;

    float fx = (FX_params_on > 0.5f) ? lerp(1.0f, 9.0f, FX_param4) : 3.0f;
    float fy = (FX_params_on > 0.5f) ? lerp(1.0f, 11.0f, FX_param5) : 2.0f;

    float x = sin(a * fx + t);
    float y = sin(a * fy + t * 1.37f);

    return float4(x * 0.85f, y * 0.85f, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    return float4(hsv2rgb(float3(frac(u + t * 0.1f), 1, 1)), 1);
}
)";


static const char* g_VertexArt_POC_Starburst_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float a = u * 6.2831853f;

    float spikes = (FX_params_on > 0.5f) ? lerp(3.0f, 32.0f, FX_param4) : 12.0f;
    float pulse = (FX_params_on > 0.5f) ? lerp(0.2f, 0.8f, FX_param5) : 0.5f;

    float radius = 0.25f +
        (0.5f + 0.5f * sin(a * spikes)) * pulse +
        sin(t * 3.0f) * 0.08f;

    float aspect = FX_Height / max(FX_Width, 1.0f);

    return float4(
        cos(a) * radius,
        sin(a) * radius * aspect,
        0,
        1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    return float4(hsv2rgb(float3(frac(u * 2.0f + t * 0.15f), 1, 1)), 1);
}
)";


static const char* g_VertexArt_POC_Orbitals_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float a = u * 6.2831853f;

    float r1 = 0.35f + 0.2f * sin(a * 7.0f + t * 2.0f);
    float r2 = 0.65f + 0.15f * cos(a * 11.0f - t * 1.5f);

    float x = cos(a + t * 0.7f) * r1;
    float y = sin(a + t * 0.7f) * r2;

    float z = sin(a * 5.0f + t) * 0.25f;

    return float4(x, y, z, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    return float4(hsv2rgb(float3(frac(u * 4.0f - t * 0.08f), 0.9f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_SpiralGalaxy_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float arms = (FX_params_on > 0.5f) ? lerp(1.0f, 8.0f, FX_param4) : 3.0f;

    float r = pow(u, 0.65f) * 0.95f;
    float a = u * 6.2831853f * arms + r * 9.0f + t * 0.4f;

    float wobble = sin(u * 80.0f + t * 3.0f) * 0.025f;
    r += wobble;

    float aspect = FX_Height / max(FX_Width, 1.0f);

    return float4(
        cos(a) * r,
        sin(a) * r * aspect,
        sin(a * 2.0f + t) * 0.05f,
        1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float v = 1.0f - u * 0.7f;
    return float4(hsv2rgb(float3(frac(0.55f + u * 0.5f + t * 0.04f), 0.75f, v)), 1);
}
)";


static const char* g_VertexArt_POC_Helix_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount - 1.0f, 1.0f);
    float a = u * 6.2831853f * 8.0f + t;

    float radius = 0.45f + 0.15f * sin(u * 40.0f + t * 2.0f);
    float y = u * 2.0f - 1.0f;

    float aspect = FX_Height / max(FX_Width, 1.0f);

    return float4(
        cos(a) * radius,
        y * 0.9f * aspect,
        sin(a) * radius,
        1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    return float4(hsv2rgb(float3(frac(u * 2.0f + t * 0.1f), 0.9f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_Vortex_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);

    float r = sqrt(u) * 0.95f;
    float a = u * 6.2831853f * 16.0f + r * 12.0f - t * 2.0f;

    float twist = sin(r * 20.0f - t * 4.0f) * 0.12f;

    float aspect = FX_Height / max(FX_Width, 1.0f);

    return float4(
        cos(a) * (r + twist),
        sin(a) * (r + twist) * aspect,
        0,
        1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    return float4(hsv2rgb(float3(frac(u * 5.0f - t * 0.1f), 1, 1)), 1);
}
)";


static const char* g_VertexArt_POC_Flower_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float a = u * 6.2831853f;

    float petals = (FX_params_on > 0.5f) ? lerp(2.0f, 20.0f, FX_param4) : 7.0f;
    float radius = 0.25f + 0.6f * abs(sin(a * petals * 0.5f + t));

    float aspect = FX_Height / max(FX_Width, 1.0f);

    return float4(
        cos(a) * radius,
        sin(a) * radius * aspect,
        sin(a * petals + t * 2.0f) * 0.08f,
        1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    return float4(hsv2rgb(float3(frac(u + t * 0.12f), 0.8f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_SineTunnel_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount - 1.0f, 1.0f);

    float depth = u * 2.0f - 1.0f;
    float angle = u * 6.2831853f * 18.0f;

    float radius = 0.15f + abs(depth) * 0.75f;
    float wobble = sin(depth * 12.0f - t * 3.0f) * 0.15f;

    float x = cos(angle + wobble) * radius;
    float y = sin(angle + wobble) * radius;

    return float4(x, y, depth * 0.4f, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    return float4(hsv2rgb(float3(frac(u * 3.0f + t * 0.06f), 1, 1)), 1);
}
)";


static const char* g_VertexArt_POC_SphereCloud_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float phi = acos(1.0f - 2.0f * u);
    float theta = 3.14159265f * (3.0f - sqrt(5.0f)) * logicalIndex;

    float radius = 0.65f + 0.08f * sin(t * 3.0f + logicalIndex * 0.17f);

    float x = sin(phi) * cos(theta) * radius;
    float y = cos(phi) * radius;
    float z = sin(phi) * sin(theta) * radius;

    float cs = cos(t * 0.3f);
    float sn = sin(t * 0.3f);

    float rx = cs * x - sn * z;
    float rz = sn * x + cs * z;

    return float4(rx, y, rz, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    return float4(hsv2rgb(float3(frac(u * 2.0f + t * 0.05f), 0.75f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_Torus_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float side = max(floor(sqrt(vertexCount)), 2.0f);
    float col = fmod((float)logicalIndex, side);
    float row = floor((float)logicalIndex / side);

    float u = col / (side - 1.0f);
    float v = row / (side - 1.0f);

    float a = u * 6.2831853f;
    float b = v * 6.2831853f;

    float major = 0.55f;
    float minor = 0.22f + 0.04f * sin(t * 2.0f + a * 5.0f);

    float r = major + cos(b) * minor;

    float x = r * cos(a);
    float y = r * sin(a);
    float z = sin(b) * minor;

    float cs = cos(t * 0.35f);
    float sn = sin(t * 0.35f);

    float rx = cs * x - sn * z;
    float rz = sn * x + cs * z;

    return float4(rx, y, rz, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    return float4(hsv2rgb(float3(frac(u + t * 0.08f), 0.9f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_ConcentricCircles_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float rings = 20.0f;
    float perRing = max(floor(vertexCount / rings), 3.0f);

    float ring = floor((float)logicalIndex / perRing);
    float point = fmod((float)logicalIndex, perRing);

    float a = point / perRing * 6.2831853f + ring * 0.15f;
    float r = (ring + 1.0f) / rings * 0.9f;

    r += sin(t * 2.0f + ring * 0.8f) * 0.025f;

    float aspect = FX_Height / max(FX_Width, 1.0f);

    return float4(cos(a) * r, sin(a) * r * aspect, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float ring = floor((float)logicalIndex / max(floor(vertexCount / 20.0f), 1.0f));
    return float4(hsv2rgb(float3(frac(ring / 20.0f + t * 0.1f), 1, 1)), 1);
}
)";


static const char* g_VertexArt_POC_Cloth_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float side = max(floor(sqrt(vertexCount)), 2.0f);

    float col = fmod((float)logicalIndex, side);
    float row = floor((float)logicalIndex / side);

    float x = col / (side - 1.0f) * 2.0f - 1.0f;
    float y = row / (side - 1.0f) * 2.0f - 1.0f;

    float wave1 = sin(x * 8.0f + t * 2.0f);
    float wave2 = cos(y * 7.0f - t * 1.7f);
    float wave3 = sin((x + y) * 10.0f + t);

    float z = (wave1 + wave2 + wave3) * 0.08f;

    return float4(x, y, z, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    return float4(hsv2rgb(float3(frac(u * 1.5f + t * 0.08f), 0.75f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_Radar_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float a = u * 6.2831853f;

    float sweep = frac(t * 0.12f) * 6.2831853f;

    float r = 0.85f;
    float d = abs(atan2(sin(a - sweep), cos(a - sweep)));

    r += max(0.0f, 0.25f - d) * 2.0f;

    float aspect = FX_Height / max(FX_Width, 1.0f);

    return float4(cos(a) * r, sin(a) * r * aspect, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float a = u * 6.2831853f;
    float sweep = frac(t * 0.12f) * 6.2831853f;
    float d = abs(atan2(sin(a - sweep), cos(a - sweep)));

    float brightness = saturate(1.0f - d * 3.0f);
    return float4(0.1f, 0.8f + brightness * 0.2f, 0.2f, 1);
}
)";


static const char* g_VertexArt_POC_Kaleidoscope_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);

    float segments = (FX_params_on > 0.5f)
        ? lerp(3.0f, 16.0f, FX_param4)
        : 6.0f;

    float a = u * 6.2831853f;

    float sector = 6.2831853f / segments;
    float localA = fmod(a, sector);

    localA = abs(localA - sector * 0.5f);

    float r = 0.15f + u * 0.75f;
    r += sin(r * 30.0f - t * 3.0f) * 0.06f;

    float finalA = localA + floor(a / sector) * sector + t * 0.15f;

    return float4(cos(finalA) * r, sin(finalA) * r, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    return float4(hsv2rgb(float3(frac(u * 6.0f + t * 0.1f), 1, 1)), 1);
}
)";


static const char* g_VertexArt_POC_DNA_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount - 1.0f, 1.0f);

    float y = u * 2.0f - 1.0f;
    float a = u * 6.2831853f * 5.0f + t;

    float x = sin(a) * 0.45f;
    float z = cos(a) * 0.25f;

    return float4(x, y * 0.9f, z, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float strand = fmod((float)logicalIndex, 2.0f);

    return float4(
        hsv2rgb(float3(frac(0.55f + strand * 0.45f + t * 0.05f), 0.85f, 1)),
        1);
}
)";


static const char* g_VertexArt_POC_RainbowWave_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);

    float x = u * 2.0f - 1.0f;
    float y = sin(x * 12.0f + t * 3.0f) * 0.35f;
    float z = cos(x * 7.0f - t * 2.0f) * 0.12f;

    return float4(x, y, z, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float brightness = 0.7f + 0.3f * sin(u * 30.0f - t * 4.0f);

    return float4(
        hsv2rgb(float3(frac(u + t * 0.1f), 1, brightness)),
        1);
}
)";


static const char* g_VertexArt_POC_AudioPulse_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float a = u * 6.2831853f;

    float audio = saturate(FX_AudioLevel);

    float pulse = 0.25f + audio * 0.65f;
    pulse += sin(t * 5.0f + a * 8.0f) * 0.04f;

    float aspect = FX_Height / max(FX_Width, 1.0f);

    return float4(
        cos(a) * pulse,
        sin(a) * pulse * aspect,
        audio * 0.25f,
        1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float audio = saturate(FX_AudioLevel);

    return float4(
        hsv2rgb(float3(frac(u + audio * 0.3f + t * 0.05f), 1, 1)),
        1);
}
)";


static const char* g_VertexArt_POC_Starfield_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float id = (float)logicalIndex;

    float x = frac(sin(id * 12.9898f) * 43758.5453f) * 2.0f - 1.0f;
    float y = frac(sin(id * 78.233f) * 24634.6345f) * 2.0f - 1.0f;

    float depth = frac(sin(id * 39.425f) * 951.135f);

    float z = frac(depth + t * 0.08f);
    float scale = 0.15f + z * 0.85f;

    x *= scale;
    y *= scale;

    return float4(x, y, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float id = (float)logicalIndex;
    float twinkle = 0.65f + 0.35f * sin(t * 6.0f + id);

    return float4(twinkle, twinkle, twinkle, 1);
}
)";


static const char* g_VertexArt_POC_PlasmaRing_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float a = u * 6.2831853f;

    float r =
        0.55f +
        sin(a * 9.0f + t * 2.0f) * 0.08f +
        cos(a * 17.0f - t * 3.0f) * 0.05f;

    float aspect = FX_Height / max(FX_Width, 1.0f);

    return float4(
        cos(a) * r,
        sin(a) * r * aspect,
        sin(a * 13.0f + t) * 0.08f,
        1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);

    float hue =
        0.55f +
        sin(u * 30.0f + t * 0.8f) * 0.15f;

    return float4(hsv2rgb(float3(frac(hue), 1, 1)), 1);
}
)";


static const char* g_VertexArt_POC_DoubleSpiral_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);

    float branch = fmod((float)logicalIndex, 2.0f);
    float a = u * 6.2831853f * 14.0f;

    if (branch > 0.5f)
        a += 3.14159265f;

    float r = 0.05f + u * 0.9f;

    return float4(
        cos(a + t * 0.5f) * r,
        sin(a + t * 0.5f) * r,
        branch * 0.05f,
        1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float branch = fmod((float)logicalIndex, 2.0f);
    float hue = branch > 0.5f ? 0.58f : 0.05f;

    return float4(
        hsv2rgb(float3(frac(hue + t * 0.04f), 0.9f, 1)),
        1);
}
)";


static const char* g_VertexArt_POC_PulseSphere_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);

    float phi = acos(1.0f - 2.0f * u);
    float theta = 6.2831853f * frac((float)logicalIndex * 0.6180339887f);

    float pulse = 0.65f +
        0.12f * sin(t * 4.0f + theta * 3.0f);

    float x = sin(phi) * cos(theta) * pulse;
    float y = cos(phi) * pulse;
    float z = sin(phi) * sin(theta) * pulse;

    return float4(x, y, z, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float v = 0.5f + 0.5f * sin(t * 3.0f + u * 20.0f);

    return float4(hsv2rgb(float3(frac(u + t * 0.08f), 0.8f, v)), 1);
}
)";


static const char* g_VertexArt_POC_TwistedGrid_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float side = max(floor(sqrt(vertexCount)), 2.0f);

    float col = fmod((float)logicalIndex, side);
    float row = floor((float)logicalIndex / side);

    float x = col / (side - 1.0f) * 2.0f - 1.0f;
    float y = row / (side - 1.0f) * 2.0f - 1.0f;

    float twist = (x * x + y * y) * 3.0f + t;

    float cs = cos(twist);
    float sn = sin(twist);

    float rx = cs * x - sn * y;
    float ry = sn * x + cs * y;

    return float4(rx, ry, sin(twist * 2.0f) * 0.08f, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    return float4(hsv2rgb(float3(frac(u * 2.0f + t * 0.1f), 0.8f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_Firework_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);

    float a = u * 6.2831853f * 20.0f;

    float seed = sin((float)logicalIndex * 17.123f) * 43758.5453f;
    float randomR = frac(seed);

    float radius = randomR * 0.9f;

    float burst = 0.5f + 0.5f * sin(t * 2.5f);
    radius *= burst;

    float aspect = FX_Height / max(FX_Width, 1.0f);

    return float4(
        cos(a) * radius,
        sin(a) * radius * aspect,
        randomR * 0.2f,
        1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);

    return float4(
        hsv2rgb(float3(frac(u * 7.0f + t * 0.2f), 0.75f, 1)),
        1);
}
)";


static const char* g_VertexArt_POC_Sonar_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);

    float a = u * 6.2831853f;
    float pulse = frac(t * 0.18f);

    float distanceToWave = abs(u - pulse);

    float radius = 0.2f + u * 0.65f;
    radius += max(0.0f, 0.18f - distanceToWave) * 2.0f;

    float aspect = FX_Height / max(FX_Width, 1.0f);

    return float4(
        cos(a) * radius,
        sin(a) * radius * aspect,
        0,
        1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u = (float)logicalIndex / max(vertexCount, 1.0f);
    float pulse = frac(t * 0.18f);
    float d = abs(u - pulse);

    float intensity = saturate(1.0f - d * 8.0f);

    return float4(0.05f, 0.5f + intensity * 0.5f, 1.0f, 1);
}
)";

// ============================================================================
// POC triangle topology shaders
// ============================================================================

static const char* g_VertexArt_POC_TrianglePulse_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint tri = logicalIndex / 3;
    uint v = logicalIndex % 3;

    float phase = (float)tri * 0.31f;

    float pulse = 0.45f + 0.35f * (0.5f + 0.5f * sin(t * 2.5f + phase));

    float a0 = -1.5707963f;
    float a1 = a0 + 2.0943951f;
    float a2 = a0 + 4.1887902f;

    float angle = (v == 0) ? a0 : ((v == 1) ? a1 : a2);

    float r = pulse;

    return float4(
        cos(angle) * r,
        sin(angle) * r,
        0,
        1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint tri = logicalIndex / 3;
    float hue = frac((float)tri * 0.021f + t * 0.08f);

    return float4(hsv2rgb(float3(hue, 0.85f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_TriangleExpandContract_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint tri = logicalIndex / 3;
    uint v = logicalIndex % 3;

    float phase = (float)tri * 0.17f;

    float scale = 0.15f +
        0.75f * (0.5f + 0.5f * sin(t * 1.8f + phase));

    float2 p0 = float2( 0.0f,  1.0f);
    float2 p1 = float2(-0.866f, -0.5f);
    float2 p2 = float2( 0.866f, -0.5f);

    float2 p = (v == 0) ? p0 : ((v == 1) ? p1 : p2);

    return float4(p * scale, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float pulse = 0.5f + 0.5f * sin(t * 1.8f);
    return float4(hsv2rgb(float3(0.08f + pulse * 0.15f, 0.9f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_TriangleRotateAndScale_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3;

    float scale = 0.55f +
        0.25f * sin(t * 2.0f);

    float angle = t * 0.9f;

    float2 p0 = float2(0, 0.9f);
    float2 p1 = float2(-0.78f, -0.45f);
    float2 p2 = float2(0.78f, -0.45f);

    float2 p = (v == 0) ? p0 : ((v == 1) ? p1 : p2);

    p *= scale;

    float cs = cos(angle);
    float sn = sin(angle);

    p = float2(
        p.x * cs - p.y * sn,
        p.x * sn + p.y * cs);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(
        hsv2rgb(float3(frac(t * 0.08f), 0.85f, 1)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangleSquashStretch_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3;

    float squash = 0.45f +
        0.45f * (0.5f + 0.5f * sin(t * 2.4f));

    float stretch = 1.5f - squash;

    float2 p0 = float2( 0.0f,  0.8f);
    float2 p1 = float2(-0.75f, -0.55f);
    float2 p2 = float2( 0.75f, -0.55f);

    float2 p = (v == 0) ? p0 : ((v == 1) ? p1 : p2);

    p.x *= stretch;
    p.y *= squash;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float v = 0.5f + 0.5f * sin(t * 2.4f);
    return float4(hsv2rgb(float3(0.55f + v * 0.2f, 0.9f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_TriangleShear_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3;

    float shear = sin(t * 1.7f) * 0.9f;

    float2 p0 = float2( 0.0f,  0.85f);
    float2 p1 = float2(-0.8f, -0.55f);
    float2 p2 = float2( 0.8f, -0.55f);

    float2 p = (v == 0) ? p0 : ((v == 1) ? p1 : p2);

    p.x += p.y * shear;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(0.5f + t * 0.1f), 0.8f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_TriangleTwist_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3;

    float2 p0 = float2( 0.0f,  0.85f);
    float2 p1 = float2(-0.8f, -0.55f);
    float2 p2 = float2( 0.8f, -0.55f);

    float2 p = (v == 0) ? p0 : ((v == 1) ? p1 : p2);

    float twist = t * 1.4f;

    float cs = cos(twist);
    float sn = sin(twist);

    float2 rotated = float2(
        p.x * cs - p.y * sn,
        p.x * sn + p.y * cs);

    float radialScale =
        0.55f +
        0.35f * sin(t * 2.0f);

    rotated *= radialScale;

    return float4(rotated, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(
        hsv2rgb(float3(frac(t * 0.12f), 1, 1)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangleOrbitVertices_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3;

    float baseAngle =
        (v == 0) ? 0.0f :
        ((v == 1) ? 2.0943951f : 4.1887902f);

    float orbit = 0.18f +
        0.22f * (0.5f + 0.5f * sin(t * 1.6f));

    float radius = 0.45f;

    float angle = baseAngle + t * 0.7f;

    float2 center = float2(
        cos(angle) * orbit,
        sin(angle) * orbit);

    float localAngle = baseAngle + t * 2.0f;

    float2 vertex = float2(
        cos(localAngle),
        sin(localAngle)) * radius;

    return float4(center + vertex, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float hue = frac((float)(logicalIndex % 3) * 0.33f + t * 0.08f);
    return float4(hsv2rgb(float3(hue, 0.85f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_TriangleBreathe_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3;

    float breathe =
        0.55f +
        0.35f * sin(t * 1.25f);

    float angle =
        -1.5707963f +
        (float)v * 2.0943951f;

    float radius =
        breathe +
        0.08f * sin(t * 3.0f + (float)v);

    return float4(
        cos(angle) * radius,
        sin(angle) * radius,
        0,
        1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float brightness =
        0.7f +
        0.3f * sin(t * 1.25f);

    return float4(
        hsv2rgb(float3(0.8f + t * 0.04f, 0.75f, brightness)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangleMelt_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3;

    float2 p0 = float2( 0.0f,  0.8f);
    float2 p1 = float2(-0.75f, -0.55f);
    float2 p2 = float2( 0.75f, -0.55f);

    float2 p = (v == 0) ? p0 : ((v == 1) ? p1 : p2);

    float melt =
        0.25f +
        0.75f * (0.5f + 0.5f * sin(t * 1.1f));

    if (v == 0)
        p.y -= melt * 0.65f;

    if (v == 1)
        p.x += melt * 0.55f;

    if (v == 2)
        p.x -= melt * 0.55f;

    p.y += sin(p.x * 7.0f + t * 2.0f) * melt * 0.15f;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float melt = 0.5f + 0.5f * sin(t * 1.1f);

    return float4(
        hsv2rgb(float3(0.03f + melt * 0.12f, 0.9f, 1)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangleFold_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3;

    float2 p0 = float2( 0.0f,  0.9f);
    float2 p1 = float2(-0.8f, -0.5f);
    float2 p2 = float2( 0.8f, -0.5f);

    float2 p = (v == 0) ? p0 : ((v == 1) ? p1 : p2);

    float fold =
        0.5f +
        0.5f * sin(t * 1.5f);

    if (v == 0)
        p.x += sin(fold * 3.14159265f) * 0.7f;

    if (v == 1)
        p.y += fold * 0.25f;

    if (v == 2)
        p.y -= fold * 0.25f;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float fold = 0.5f + 0.5f * sin(t * 1.5f);

    return float4(
        hsv2rgb(float3(frac(0.15f + fold * 0.35f), 0.9f, 1)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangleMorphToDiamond_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    // Smooth 0 -> 1 -> 0 cycle.
    float morph = 0.5f + 0.5f * sin(t * 1.2f);

    // Start shape: upward-pointing triangle.
    float2 triangleTop    = float2( 0.0f,  0.9f);
    float2 triangleLeft   = float2(-0.8f, -0.6f);
    float2 triangleRight  = float2( 0.8f, -0.6f);

    // Target shape: genuine diamond.
    float2 diamondTop     = float2( 0.0f,  0.95f);
    float2 diamondLeft    = float2(-0.72f, 0.0f);
    float2 diamondBottom  = float2( 0.0f, -0.95f);
    float2 diamondRight   = float2( 0.72f, 0.0f);

    float2 p;

    if (triIdx == 0u)
    {
        // Triangle 0:
        // triangleTop -> triangleLeft -> triangleRight
        //
        // Morphs into:
        // diamondTop -> diamondLeft -> diamondBottom

        float2 a = lerp(triangleTop,   diamondTop,    morph);
        float2 b = lerp(triangleLeft,  diamondLeft,   morph);
        float2 c = lerp(triangleRight, diamondBottom, morph);

        p = (vertIdx == 0u) ? a :
            (vertIdx == 1u) ? b : c;
    }
    else
    {
        // Triangle 1 starts collapsed into the triangle's
        // right-hand side and progressively opens to become
        // the right half of the diamond.

        float2 a = lerp(triangleTop,   diamondTop,    morph);
        float2 b = lerp(triangleRight, diamondBottom,  morph);
        float2 c = lerp(triangleRight, diamondRight,  morph);

        p = (vertIdx == 0u) ? a :
            (vertIdx == 1u) ? b : c;
    }

    // Gentle continuous rotation.
    float angle = sin(t * 0.45f) * 0.35f;

    float s = sin(angle);
    float c = cos(angle);

    float2 rotated = float2(
        p.x * c - p.y * s,
        p.x * s + p.y * c
    );

    return float4(rotated, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;

    float hue = frac(
        (float)triIdx * 0.18f +
        t * 0.08f
    );

    return float4(
        hsv2rgb(float3(hue, 0.85f, 1.0f)),
        1.0f
    );
}
)";


static const char* g_VertexArt_POC_TriangleWaveVertices_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3;

    float2 p0 = float2( 0.0f,  0.85f);
    float2 p1 = float2(-0.8f, -0.55f);
    float2 p2 = float2( 0.8f, -0.55f);

    float2 p = (v == 0) ? p0 : ((v == 1) ? p1 : p2);

    float wave =
        sin(t * 2.0f + p.x * 6.0f) * 0.2f;

    p.y += wave;

    p.x +=
        sin(t * 1.3f + p.y * 5.0f) * 0.15f;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float wave = 0.5f + 0.5f * sin(t * 2.0f);

    return float4(
        hsv2rgb(float3(0.45f + wave * 0.2f, 0.9f, 1)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangleHeartbeat_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3;

    float heartbeat =
        0.55f +
        0.35f * pow(
            max(0.0f, sin(t * 3.0f)),
            8.0f);

    float2 p0 = float2( 0.0f,  0.85f);
    float2 p1 = float2(-0.8f, -0.55f);
    float2 p2 = float2( 0.8f, -0.55f);

    float2 p = (v == 0) ? p0 : ((v == 1) ? p1 : p2);

    p *= heartbeat;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float beat =
        pow(max(0.0f, sin(t * 3.0f)), 8.0f);

    return float4(
        hsv2rgb(float3(0.98f, 0.8f, 0.65f + beat * 0.35f)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangleSpinPulse_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3;

    float pulse =
        0.55f +
        0.25f * sin(t * 2.0f);

    float angle =
        t * 1.7f;

    float2 p0 = float2( 0.0f,  0.9f);
    float2 p1 = float2(-0.8f, -0.55f);
    float2 p2 = float2( 0.8f, -0.55f);

    float2 p = (v == 0) ? p0 : ((v == 1) ? p1 : p2);

    p *= pulse;

    float cs = cos(angle);
    float sn = sin(angle);

    p = float2(
        p.x * cs - p.y * sn,
        p.x * sn + p.y * cs);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float pulse = 0.5f + 0.5f * sin(t * 2.0f);

    return float4(
        hsv2rgb(float3(frac(t * 0.12f + pulse * 0.2f), 1, 1)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangleWobble_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3;

    float2 p0 = float2( 0.0f,  0.85f);
    float2 p1 = float2(-0.8f, -0.55f);
    float2 p2 = float2( 0.8f, -0.55f);

    float2 p = (v == 0) ? p0 : ((v == 1) ? p1 : p2);

    float phase = (float)v * 2.0943951f;

    p.x += sin(t * 2.1f + phase) * 0.25f;
    p.y += cos(t * 1.7f + phase) * 0.18f;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float v = (float)(logicalIndex % 3);

    return float4(
        hsv2rgb(float3(frac(v * 0.33f + t * 0.07f), 0.85f, 1)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangleBend_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3;

    float2 p0 = float2( 0.0f,  0.9f);
    float2 p1 = float2(-0.8f, -0.55f);
    float2 p2 = float2( 0.8f, -0.55f);

    float2 p = (v == 0) ? p0 : ((v == 1) ? p1 : p2);

    float bend =
        sin(t * 1.4f) * 0.8f;

    p.x += bend * p.y * p.y;

    float scale =
        0.65f +
        0.2f * sin(t * 2.1f);

    p *= scale;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float bend = 0.5f + 0.5f * sin(t * 1.4f);

    return float4(
        hsv2rgb(float3(0.3f + bend * 0.3f, 0.85f, 1)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangleExplodeContract_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3;

    float2 p0 = float2( 0.0f,  0.85f);
    float2 p1 = float2(-0.75f, -0.55f);
    float2 p2 = float2( 0.75f, -0.55f);

    float2 p = (v == 0) ? p0 : ((v == 1) ? p1 : p2);

    float amount =
        0.05f +
        0.85f * (0.5f + 0.5f * sin(t * 1.0f));

    float2 center = float2(0, 0);

    p = lerp(p, p * 1.8f, amount);

    // Add a small rotating displacement while expanded.
    float angle = t * 1.8f + (float)v * 2.0943951f;

    p += float2(
        cos(angle),
        sin(angle)) * amount * 0.18f;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float amount =
        0.5f +
        0.5f * sin(t);

    return float4(
        hsv2rgb(float3(0.02f + amount * 0.08f, 0.9f, 1)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangleRiseFall_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3;

    float2 p0 = float2( 0.0f,  0.85f);
    float2 p1 = float2(-0.8f, -0.55f);
    float2 p2 = float2( 0.8f, -0.55f);

    float2 p = (v == 0) ? p0 : ((v == 1) ? p1 : p2);

    float amount =
        0.5f +
        0.5f * sin(t * 1.25f);

    float vertical =
        sin(amount * 3.14159265f) * 0.75f;

    p.y += vertical;

    p.x *=
        0.65f +
        amount * 0.55f;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float amount = 0.5f + 0.5f * sin(t * 1.25f);

    return float4(
        hsv2rgb(float3(0.6f + amount * 0.25f, 0.9f, 1)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangleMorphSquircle_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3;

    float2 p0 = float2( 0.0f,  0.9f);
    float2 p1 = float2(-0.8f, -0.55f);
    float2 p2 = float2( 0.8f, -0.55f);

    float2 p = (v == 0) ? p0 : ((v == 1) ? p1 : p2);

    float morph =
        0.5f +
        0.5f * sin(t * 0.8f);

    float2 curved = p;

    curved.x *=
        1.0f -
        0.25f * abs(p.y);

    curved.y +=
        sin(p.x * 4.0f) *
        morph * 0.18f;

    p = lerp(p, curved, morph);

    float scale =
        0.55f +
        morph * 0.35f;

    p *= scale;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float morph = 0.5f + 0.5f * sin(t * 0.8f);

    return float4(
        hsv2rgb(float3(0.75f + morph * 0.2f, 0.8f, 1)),
        1);
}
)";


// ============================================================================
// Triangle-built polygon POC shaders
// ============================================================================

static const char* g_VertexArt_POC_TrianglesFormRotatingHexagon_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float triCount = max(floor(vertexCount / 3.0f), 1.0f);

    // Six triangles form a hexagonal rosette.
    float segment = fmod((float)triIdx, 6.0f);
    float angle = segment * 1.04719755f + t * 0.6f;

    float innerRadius = 0.22f;
    float outerRadius = 0.72f;

    float pulse = 0.85f + 0.15f * sin(t * 2.0f + segment);

    innerRadius *= pulse;
    outerRadius *= pulse;

    float2 p0 = float2(0, 0);
    float2 p1 = float2(
        cos(angle) * outerRadius,
        sin(angle) * outerRadius);
    float2 p2 = float2(
        cos(angle + 1.04719755f) * innerRadius,
        sin(angle + 1.04719755f) * innerRadius);

    float2 p = (vertIdx == 0u) ? p0 : ((vertIdx == 1u) ? p1 : p2);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;

    return float4(
        hsv2rgb(float3(
            frac((float)triIdx / 6.0f + t * 0.08f),
            0.85f,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesExpandIntoHexagon_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float segment = fmod((float)triIdx, 6.0f);

    float phase = 0.5f + 0.5f * sin(t * 1.2f);

    float centerRadius = 0.12f + phase * 0.32f;
    float outerRadius = 0.18f + phase * 0.62f;

    float a0 = segment * 1.04719755f + t * 0.25f;
    float a1 = a0 + 1.04719755f;

    float2 p0 = float2(
        cos(a0) * centerRadius,
        sin(a0) * centerRadius);

    float2 p1 = float2(
        cos(a0) * outerRadius,
        sin(a0) * outerRadius);

    float2 p2 = float2(
        cos(a1) * outerRadius,
        sin(a1) * outerRadius);

    float2 p = (vertIdx == 0u) ? p0 : ((vertIdx == 1u) ? p1 : p2);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float phase = 0.5f + 0.5f * sin(t * 1.2f);

    return float4(
        hsv2rgb(float3(
            0.1f + phase * 0.15f,
            0.9f,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesRotateIntoSquare_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float segment = fmod((float)triIdx, 4.0f);

    float morph = 0.5f + 0.5f * sin(t * 1.0f);

    float radius = lerp(0.35f, 0.68f, morph);

    float a0 = segment * 1.5707963f + t * 0.5f;
    float a1 = a0 + 1.5707963f;

    float2 center = float2(
        cos(a0) * 0.08f,
        sin(a0) * 0.08f);

    float2 p0 = center;

    float2 p1 = float2(
        cos(a0) * radius,
        sin(a0) * radius);

    float2 p2 = float2(
        cos(a1) * radius,
        sin(a1) * radius);

    float2 p = (vertIdx == 0u) ? p0 : ((vertIdx == 1u) ? p1 : p2);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float morph = 0.5f + 0.5f * sin(t);

    return float4(
        hsv2rgb(float3(
            0.55f + morph * 0.2f,
            0.85f,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesRotateIntoPentagon_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float segment = fmod((float)triIdx, 5.0f);

    float morph = 0.5f + 0.5f * sin(t * 0.9f);

    float innerRadius = lerp(0.05f, 0.38f, morph);
    float outerRadius = lerp(0.25f, 0.82f, morph);

    float a0 = segment * 1.25663706f + t * 0.35f;
    float a1 = a0 + 1.25663706f;

    float2 p0 = float2(
        cos(a0) * innerRadius,
        sin(a0) * innerRadius);

    float2 p1 = float2(
        cos(a0) * outerRadius,
        sin(a0) * outerRadius);

    float2 p2 = float2(
        cos(a1) * outerRadius,
        sin(a1) * outerRadius);

    float2 p = (vertIdx == 0u) ? p0 : ((vertIdx == 1u) ? p1 : p2);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;

    return float4(
        hsv2rgb(float3(
            frac((float)triIdx / 5.0f + t * 0.06f),
            0.9f,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesRotateIntoStar_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float segment = fmod((float)triIdx, 10.0f);

    float morph = 0.5f + 0.5f * sin(t * 1.15f);

    float outerRadius =
        lerp(0.35f, 0.85f, morph);

    float innerRadius =
        lerp(0.12f, 0.32f, morph);

    float a0 = segment * 0.62831853f + t * 0.4f;
    float a1 = a0 + 0.62831853f;

    float2 p0 = float2(
        cos(a0) * innerRadius,
        sin(a0) * innerRadius);

    float2 p1 = float2(
        cos(a0) * outerRadius,
        sin(a0) * outerRadius);

    float2 p2 = float2(
        cos(a1) * innerRadius,
        sin(a1) * innerRadius);

    float2 p = (vertIdx == 0u) ? p0 : ((vertIdx == 1u) ? p1 : p2);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float morph = 0.5f + 0.5f * sin(t * 1.15f);

    return float4(
        hsv2rgb(float3(
            0.92f + morph * 0.08f,
            0.85f,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesSpinStarburst_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float segment = fmod((float)triIdx, 12.0f);

    float pulse =
        0.4f +
        0.45f * (0.5f + 0.5f * sin(t * 2.0f));

    float angle =
        segment * 0.523598776f +
        t * 0.8f;

    float tipRadius =
        pulse *
        (0.75f + 0.25f * sin(t * 3.0f + segment));

    float sideRadius = pulse * 0.15f;

    float2 p0 = float2(
        cos(angle) * tipRadius,
        sin(angle) * tipRadius);

    float2 p1 = float2(
        cos(angle - 0.22f) * sideRadius,
        sin(angle - 0.22f) * sideRadius);

    float2 p2 = float2(
        cos(angle + 0.22f) * sideRadius,
        sin(angle + 0.22f) * sideRadius);

    float2 p = (vertIdx == 0u) ? p0 : ((vertIdx == 1u) ? p1 : p2);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;

    return float4(
        hsv2rgb(float3(
            frac((float)triIdx / 12.0f + t * 0.1f),
            1,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesFormRotatingOctagon_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float segment = fmod((float)triIdx, 8.0f);

    float morph =
        0.5f +
        0.5f * sin(t * 0.8f);

    float outerRadius =
        0.35f +
        morph * 0.5f;

    float innerRadius =
        0.03f +
        morph * 0.12f;

    float a0 =
        segment * 0.785398163f +
        t * 0.45f;

    float a1 = a0 + 0.785398163f;

    float2 p0 = float2(
        cos(a0) * innerRadius,
        sin(a0) * innerRadius);

    float2 p1 = float2(
        cos(a0) * outerRadius,
        sin(a0) * outerRadius);

    float2 p2 = float2(
        cos(a1) * outerRadius,
        sin(a1) * outerRadius);

    float2 p = (vertIdx == 0u) ? p0 : ((vertIdx == 1u) ? p1 : p2);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float morph =
        0.5f +
        0.5f * sin(t * 0.8f);

    return float4(
        hsv2rgb(float3(
            0.35f + morph * 0.25f,
            0.85f,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesFormRotatingDecagon_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float segment = fmod((float)triIdx, 10.0f);

    float scale =
        0.45f +
        0.3f * sin(t * 1.4f);

    float angle =
        segment * 0.62831853f +
        t * 0.5f;

    float nextAngle =
        angle + 0.62831853f;

    float2 p0 = float2(
        cos(angle) * 0.06f,
        sin(angle) * 0.06f);

    float2 p1 = float2(
        cos(angle) * scale,
        sin(angle) * scale);

    float2 p2 = float2(
        cos(nextAngle) * scale,
        sin(nextAngle) * scale);

    float2 p = (vertIdx == 0u) ? p0 : ((vertIdx == 1u) ? p1 : p2);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;

    return float4(
        hsv2rgb(float3(
            frac((float)triIdx / 10.0f + t * 0.07f),
            0.9f,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesCollapseToCenter_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float segment = fmod((float)triIdx, 12.0f);

    float phase =
        0.5f +
        0.5f * sin(t * 1.0f);

    float radius =
        0.85f * (1.0f - phase);

    float angle =
        segment * 0.523598776f +
        t * 0.5f;

    float2 center = float2(
        cos(angle) * radius,
        sin(angle) * radius);

    float2 p0 = center;

    float2 p1 = center + float2(
        cos(angle) * 0.18f,
        sin(angle) * 0.18f);

    float2 p2 = center + float2(
        cos(angle + 0.25f) * 0.18f,
        sin(angle + 0.25f) * 0.18f);

    p0 *= (1.0f - phase);
    p1 *= (1.0f - phase);
    p2 *= (1.0f - phase);

    float2 p = (vertIdx == 0u) ? p0 : ((vertIdx == 1u) ? p1 : p2);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float phase = 0.5f + 0.5f * sin(t);

    return float4(
        hsv2rgb(float3(0.6f + phase * 0.3f, 0.9f, 1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesExpandFromCenter_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float segment = fmod((float)triIdx, 16.0f);

    float phase =
        0.5f +
        0.5f * sin(t * 1.1f);

    // Triangles move radially outward from the centre.
    float radius =
        phase * 0.85f;

    float angle =
        segment * 0.392699082f +
        t * 0.4f;

    float2 direction = float2(
        cos(angle),
        sin(angle));

    float2 tangent = float2(
        -direction.y,
        direction.x);

    float triangleSize =
        0.025f +
        phase * 0.075f;

    // The triangle has a radial base and a tangential width.
    float2 p0 =
        direction * max(radius - triangleSize, 0.0f);

    float2 p1 =
        direction * (radius + triangleSize);

    float2 p2 =
        direction * (radius - triangleSize) +
        tangent * triangleSize * 1.8f;

    float2 p =
        (vertIdx == 0u)
        ? p0
        : ((vertIdx == 1u) ? p1 : p2);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;

    return float4(
        hsv2rgb(float3(
            frac((float)triIdx / 16.0f + t * 0.08f),
            0.9f,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesOrbitAndRotatePolygon_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float segment = fmod((float)triIdx, 8.0f);

    float polygonRotation = t * 0.7f;

    float orbitAngle =
        segment * 0.785398163f +
        polygonRotation;

    float orbitRadius =
        0.45f +
        0.18f * sin(t * 1.5f + segment);

    float centerX = cos(orbitAngle) * orbitRadius;
    float centerY = sin(orbitAngle) * orbitRadius;

    float localAngle =
        polygonRotation +
        (float)vertIdx * 2.0943951f;

    float localRadius =
        0.12f +
        0.08f * sin(t * 2.0f + segment);

    float2 p = float2(
        centerX + cos(localAngle) * localRadius,
        centerY + sin(localAngle) * localRadius);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;

    return float4(
        hsv2rgb(float3(
            frac((float)triIdx / 8.0f + t * 0.05f),
            0.8f,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesMorphPolygonSides_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float morph =
        0.5f +
        0.5f * sin(t * 0.7f);

    // Continuously morph between 3, 4, 5, 6, 7 and 8 sides.
    float sideCount =
        3.0f + morph * 5.0f;

    float segment =
        fmod((float)triIdx, 8.0f);

    float sideAngle =
        6.2831853f / sideCount;

    float angle0 =
        segment * sideAngle +
        t * 0.35f;

    float angle1 =
        angle0 + sideAngle;

    float radius =
        0.3f + morph * 0.55f;

    float2 p0 = float2(
        cos(angle0) * 0.04f,
        sin(angle0) * 0.04f);

    float2 p1 = float2(
        cos(angle0) * radius,
        sin(angle0) * radius);

    float2 p2 = float2(
        cos(angle1) * radius,
        sin(angle1) * radius);

    float2 p = (vertIdx == 0u) ? p0 : ((vertIdx == 1u) ? p1 : p2);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float morph =
        0.5f +
        0.5f * sin(t * 0.7f);

    return float4(
        hsv2rgb(float3(
            frac(morph * 0.8f + t * 0.05f),
            0.9f,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesSpiralPolygon_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float k = (float)triIdx;

    float radius =
        0.015f * pow(1.12f, k);

    float angle =
        k * 0.55f +
        t * 0.7f;

    float triangleScale =
        0.025f +
        radius * 0.18f;

    float2 center = float2(
        cos(angle) * radius,
        sin(angle) * radius);

    float localAngle =
        angle +
        (float)vertIdx * 2.0943951f;

    float2 p =
        center +
        float2(
            cos(localAngle),
            sin(localAngle)) *
        triangleScale;

    float pulse =
        0.75f +
        0.25f * sin(t * 2.0f + k * 0.25f);

    p *= pulse;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;

    return float4(
        hsv2rgb(float3(
            frac((float)triIdx * 0.025f + t * 0.08f),
            0.85f,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesRotateScaleIndependently_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float k = (float)triIdx;

    float columns = 8.0f;
    float rows = 8.0f;

    float col = fmod(k, columns);
    float row = floor(k / columns);

    float x = (col / (columns - 1.0f)) * 1.8f - 0.9f;
    float y = (row / (rows - 1.0f)) * 1.8f - 0.9f;

    float phase = k * 0.27f;

    float scale =
        0.035f +
        0.055f *
        (0.5f + 0.5f * sin(t * 2.0f + phase));

    float angle =
        t * 0.8f +
        phase;

    float localAngle =
        (float)vertIdx * 2.0943951f;

    float2 p = float2(
        cos(localAngle) * scale,
        sin(localAngle) * scale);

    float cs = cos(angle);
    float sn = sin(angle);

    p = float2(
        p.x * cs - p.y * sn,
        p.x * sn + p.y * cs);

    p += float2(x, y);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;

    return float4(
        hsv2rgb(float3(
            frac((float)triIdx * 0.025f + t * 0.05f),
            0.85f,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesBuildGrowingFlower_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float petal = fmod((float)triIdx, 12.0f);

    float angle =
        petal * 0.523598776f +
        t * 0.35f;

    float breathe =
        0.5f +
        0.5f * sin(t * 1.4f);

    float petalLength =
        0.25f +
        breathe * 0.55f;

    float petalWidth =
        0.05f +
        breathe * 0.13f;

    float2 center = float2(
        cos(angle) * 0.08f,
        sin(angle) * 0.08f);

    float2 direction = float2(
        cos(angle),
        sin(angle));

    float2 tangent = float2(
        -direction.y,
        direction.x);

    float2 p0 = center;

    float2 p1 =
        center +
        direction * petalLength +
        tangent * petalWidth;

    float2 p2 =
        center +
        direction * petalLength -
        tangent * petalWidth;

    float2 p =
        (vertIdx == 0u) ? p0 :
        ((vertIdx == 1u) ? p1 : p2);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;

    return float4(
        hsv2rgb(float3(
            frac((float)triIdx / 12.0f + t * 0.05f),
            0.85f,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesFlowerPetalsRotate_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float petal = fmod((float)triIdx, 16.0f);

    float angle =
        petal * 0.392699082f +
        t * 0.5f;

    float pulse =
        0.5f +
        0.5f * sin(t * 2.0f + petal * 0.5f);

    float inner =
        0.08f +
        pulse * 0.08f;

    float outer =
        0.3f +
        pulse * 0.55f;

    float width =
        0.03f +
        pulse * 0.12f;

    float2 direction =
        float2(cos(angle), sin(angle));

    float2 tangent =
        float2(-direction.y, direction.x);

    float2 p0 =
        direction * inner;

    float2 p1 =
        direction * outer +
        tangent * width;

    float2 p2 =
        direction * outer -
        tangent * width;

    float2 p =
        (vertIdx == 0u) ? p0 :
        ((vertIdx == 1u) ? p1 : p2);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;

    return float4(
        hsv2rgb(float3(
            frac((float)triIdx / 16.0f + t * 0.06f),
            0.9f,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesBuildRotatingGear_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float tooth = fmod((float)triIdx, 16.0f);

    float angle =
        tooth * 0.392699082f +
        t * 0.4f;

    float innerRadius = 0.45f;
    float outerRadius =
        0.62f +
        0.10f * sin(t * 2.0f);

    float toothPhase = fmod(tooth, 2.0f);

    float radius =
        (toothPhase < 1.0f)
        ? outerRadius
        : innerRadius;

    float width = 0.20f;

    float2 p0 = float2(
        cos(angle) * 0.05f,
        sin(angle) * 0.05f);

    float2 p1 = float2(
        cos(angle - width) * radius,
        sin(angle - width) * radius);

    float2 p2 = float2(
        cos(angle + width) * radius,
        sin(angle + width) * radius);

    float2 p =
        (vertIdx == 0u) ? p0 :
        ((vertIdx == 1u) ? p1 : p2);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;

    return float4(
        hsv2rgb(float3(
            frac((float)triIdx / 16.0f + t * 0.04f),
            0.8f,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesExplodeIntoCircle_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float count =
        max(floor(vertexCount / 3.0f), 1.0f);

    float u =
        (float)triIdx / count;

    float angle =
        u * 6.2831853f +
        t * 0.35f;

    float phase =
        0.5f +
        0.5f * sin(t * 1.2f);

    float radius =
        0.05f +
        phase * 0.85f;

    float2 center =
        float2(
            cos(angle) * radius,
            sin(angle) * radius);

    float localScale =
        0.02f +
        0.08f * phase;

    float localAngle =
        angle +
        (float)vertIdx * 2.0943951f;

    float2 p =
        center +
        float2(
            cos(localAngle),
            sin(localAngle)) *
        localScale;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float u =
        (float)(logicalIndex / 3u) /
        max(floor(vertexCount / 3.0f), 1.0f);

    return float4(
        hsv2rgb(float3(
            frac(u + t * 0.08f),
            0.9f,
            1)),
        1);
}
)";


static const char* g_VertexArt_POC_TrianglesCollapseFromPolygon_Source = R"(
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float segment = fmod((float)triIdx, 10.0f);

    float phase =
        0.5f +
        0.5f * sin(t * 0.8f);

    float radius =
        lerp(0.04f, 0.8f, phase);

    float angle =
        segment * 0.62831853f +
        t * 0.3f;

    float2 p0 =
        float2(
            cos(angle) * radius,
            sin(angle) * radius);

    float2 p1 =
        float2(
            cos(angle + 0.62831853f) * radius,
            sin(angle + 0.62831853f) * radius);

    float2 p2 =
        float2(
            cos(angle) * radius * 0.15f,
            sin(angle) * radius * 0.15f);

    float2 p =
        (vertIdx == 0u) ? p0 :
        ((vertIdx == 1u) ? p1 : p2);

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float phase =
        0.5f +
        0.5f * sin(t * 0.8f);

    return float4(
        hsv2rgb(float3(
            0.5f + phase * 0.25f,
            0.85f,
            1)),
        1);
}
)";

static const char* g_VertexArt_POC_TriangulatedTriangleToSquare_Source = R"(
float PolygonRadius(float angle, float sides, float apothem)
{
    float sector = 6.283185307f / sides;
    float local = fmod(angle + sector * 0.5f, sector) - sector * 0.5f;
    return apothem / cos(local);
}

float2 ShapePoint(float angle, float sides, float radius)
{
    float r = PolygonRadius(angle, sides, radius);
    return float2(cos(angle), sin(angle)) * r;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float morph = 0.5f + 0.5f * sin(t * 0.9f);

    float angle0 = (float)triIdx * 0.523598776f + t * 0.25f;
    float angle1 = (float)(triIdx + 1u) * 0.523598776f + t * 0.25f;

    float2 p0 = float2(0, 0);

    float2 trianglePoint0 = ShapePoint(angle0, 3.0f, 0.48f);
    float2 trianglePoint1 = ShapePoint(angle1, 3.0f, 0.48f);

    float2 squarePoint0 = ShapePoint(angle0, 4.0f, 0.52f);
    float2 squarePoint1 = ShapePoint(angle1, 4.0f, 0.52f);

    float2 p1 = lerp(trianglePoint0, squarePoint0, morph);
    float2 p2 = lerp(trianglePoint1, squarePoint1, morph);

    float2 p =
        (vertIdx == 0u) ? p0 :
        ((vertIdx == 1u) ? p1 : p2);

    float aspect = FX_Width / max(FX_Height, 1.0f);
    p.x /= aspect;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float morph = 0.5f + 0.5f * sin(t * 0.9f);

    return float4(
        hsv2rgb(float3(
            0.08f + morph * 0.12f,
            0.9f,
            1.0f)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangulatedSquareToOctagon_Source = R"(
float PolygonRadius(float angle, float sides, float apothem)
{
    float sector = 6.283185307f / sides;

    float local =
        fmod(angle + sector * 0.5f, sector) -
        sector * 0.5f;

    return apothem / cos(local);
}

float2 ShapePoint(float angle, float sides, float apothem)
{
    float radius =
        PolygonRadius(angle, sides, apothem);

    return float2(cos(angle), sin(angle)) * radius;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    // Square <-> octagon.
    float morph =
        0.5f + 0.5f * sin(t * 0.8f);

    // Eight corresponding perimeter positions.
    // 22.5 degree offset places the octagon vertices
    // between the square's corner directions.
    float angle0 =
        -0.392699082f +
        (float)triIdx * 0.785398163f +
        t * 0.25f;

    float angle1 =
        -0.392699082f +
        (float)(triIdx + 1u) * 0.785398163f +
        t * 0.25f;

    float2 square0 =
        ShapePoint(angle0, 4.0f, 0.48f);

    float2 square1 =
        ShapePoint(angle1, 4.0f, 0.48f);

    float2 octagon0 =
        ShapePoint(angle0, 8.0f, 0.48f);

    float2 octagon1 =
        ShapePoint(angle1, 8.0f, 0.48f);

    float2 p1 =
        lerp(square0, octagon0, morph);

    float2 p2 =
        lerp(square1, octagon1, morph);

    float2 p =
        (vertIdx == 0u)
            ? float2(0, 0)
            : ((vertIdx == 1u) ? p1 : p2);
 
   float aspect = FX_Width / max(FX_Height, 1.0f);
    p.x /= aspect;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;

    return float4(
        hsv2rgb(float3(
            frac((float)triIdx / 8.0f + t * 0.04f),
            0.85f,
            1.0f)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangulatedPentagonToStar_Source = R"(
float PolygonRadius(float angle, float sides, float apothem)
{
    float sector = 6.283185307f / sides;
    float local = fmod(angle + sector * 0.5f, sector) - sector * 0.5f;
    return apothem / cos(local);
}

float2 ShapePoint(float angle, float sides, float radius)
{
    float r = PolygonRadius(angle, sides, radius);
    return float2(cos(angle), sin(angle)) * r;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float morph =
        0.5f + 0.5f * sin(t * 0.85f);

    float angle0 =
        (float)triIdx * 0.628318531f + t * 0.25f;

    float angle1 =
        (float)(triIdx + 1u) * 0.628318531f + t * 0.25f;

    float pentagonRadius0 =
        PolygonRadius(angle0, 5.0f, 0.50f);

    float pentagonRadius1 =
        PolygonRadius(angle1, 5.0f, 0.50f);

    float starRadius0 =
        ((triIdx & 1u) == 0u) ? 0.78f : 0.34f;

    float starRadius1 =
        (((triIdx + 1u) & 1u) == 0u) ? 0.78f : 0.34f;

    float2 p1 =
        lerp(
            float2(cos(angle0), sin(angle0)) * pentagonRadius0,
            float2(cos(angle0), sin(angle0)) * starRadius0,
            morph);

    float2 p2 =
        lerp(
            float2(cos(angle1), sin(angle1)) * pentagonRadius1,
            float2(cos(angle1), sin(angle1)) * starRadius1,
            morph);

    float2 p =
        (vertIdx == 0u) ? float2(0, 0) :
        ((vertIdx == 1u) ? p1 : p2);

    float aspect = FX_Width / max(FX_Height, 1.0f);
    p.x /= aspect;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;

    return float4(
        hsv2rgb(float3(
            frac((float)triIdx / 10.0f + t * 0.05f),
            0.9f,
            1.0f)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangulatedCircleToFlower_Source = R"(
float2 ShapePoint(float angle, float morph)
{
    float baseRadius = 0.52f;

    float flowerRadius =
        baseRadius +
        0.22f * (0.5f + 0.5f * cos(angle * 6.0f));

    float radius =
        lerp(baseRadius, flowerRadius, morph);

    return float2(cos(angle), sin(angle)) * radius;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float morph =
        0.5f + 0.5f * sin(t * 0.75f);

    float angle0 =
        (float)triIdx * 0.523598776f + t * 0.3f;

    float angle1 =
        (float)(triIdx + 1u) * 0.523598776f + t * 0.3f;

    float2 hex0 =
        ShapePoint(angle0, 0.0f);

    float2 hex1 =
        ShapePoint(angle1, 0.0f);

    float2 flower0 =
        ShapePoint(angle0, 1.0f);

    float2 flower1 =
        ShapePoint(angle1, 1.0f);

    float2 p1 = lerp(hex0, flower0, morph);
    float2 p2 = lerp(hex1, flower1, morph);

    float2 p =
        (vertIdx == 0u) ? float2(0, 0) :
        ((vertIdx == 1u) ? p1 : p2);

    float aspect = FX_Width / max(FX_Height, 1.0f);
    p.x /= aspect;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(
        hsv2rgb(float3(
            0.30f + 0.10f * sin(t * 0.4f),
            0.85f,
            1.0f)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangulatedHexagonToGear_Source = R"(
float PolygonRadius(float angle, float sides, float apothem)
{
    float sector = 6.283185307f / sides;
    float local = fmod(angle + sector * 0.5f, sector) - sector * 0.5f;
    return apothem / cos(local);
}

float2 ShapePoint(float angle, uint index, float morph)
{
    float hexRadius =
        PolygonRadius(angle, 6.0f, 0.48f);

    float gearRadius =
        ((index & 1u) == 0u)
        ? 0.72f
        : 0.48f;

    float radius =
        lerp(hexRadius, gearRadius, morph);

    return float2(cos(angle), sin(angle)) * radius;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float morph =
        0.5f + 0.5f * sin(t * 0.9f);

    float angle0 =
        (float)triIdx * 0.523598776f + t * 0.25f;

    float angle1 =
        (float)(triIdx + 1u) * 0.523598776f + t * 0.25f;

    float2 p1 =
        ShapePoint(angle0, triIdx, morph);

    float2 p2 =
        ShapePoint(angle1, triIdx + 1u, morph);

    float2 p =
        (vertIdx == 0u) ? float2(0, 0) :
        ((vertIdx == 1u) ? p1 : p2);

    float aspect = FX_Width / max(FX_Height, 1.0f);
    p.x /= aspect;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;

    return float4(
        hsv2rgb(float3(
            frac((float)triIdx / 12.0f + t * 0.04f),
            0.8f,
            1.0f)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangulatedCircleToStar_Source = R"(
float2 CirclePoint(float angle, float radius)
{
    return float2(cos(angle), sin(angle)) * radius;
}

float2 StarPoint(float angle, uint index)
{
    float radius =
        ((index & 1u) == 0u)
        ? 0.78f
        : 0.32f;

    return float2(cos(angle), sin(angle)) * radius;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float morph =
        0.5f + 0.5f * sin(t * 0.7f);

    float angle0 =
        (float)triIdx * 0.523598776f + t * 0.35f;

    float angle1 =
        (float)(triIdx + 1u) * 0.523598776f + t * 0.35f;

    float2 circle0 =
        CirclePoint(angle0, 0.58f);

    float2 circle1 =
        CirclePoint(angle1, 0.58f);

    float2 star0 =
        StarPoint(angle0, triIdx);

    float2 star1 =
        StarPoint(angle1, triIdx + 1u);

    float2 p1 = lerp(circle0, star0, morph);
    float2 p2 = lerp(circle1, star1, morph);

    float2 p =
        (vertIdx == 0u) ? float2(0, 0) :
        ((vertIdx == 1u) ? p1 : p2);

    float aspect = FX_Width / max(FX_Height, 1.0f);
    p.x /= aspect;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float morph =
        0.5f + 0.5f * sin(t * 0.7f);

    return float4(
        hsv2rgb(float3(
            0.85f + morph * 0.12f,
            0.85f,
            1.0f)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangulatedCircleToFlower_Source1 = R"(
float2 ShapePoint(float angle, float morph)
{
    float circleRadius = 0.56f;

    float flowerRadius =
        0.56f +
        0.18f * cos(angle * 6.0f);

    float radius =
        lerp(circleRadius, flowerRadius, morph);

    return float2(cos(angle), sin(angle)) * radius;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float morph =
        0.5f + 0.5f * sin(t * 0.8f);

    float angle0 =
        (float)triIdx * 0.523598776f + t * 0.3f;

    float angle1 =
        (float)(triIdx + 1u) * 0.523598776f + t * 0.3f;

    float2 p1 =
        ShapePoint(angle0, morph);

    float2 p2 =
        ShapePoint(angle1, morph);

    float2 p =
        (vertIdx == 0u) ? float2(0, 0) :
        ((vertIdx == 1u) ? p1 : p2);

    float aspect = FX_Width / max(FX_Height, 1.0f);
    p.x /= aspect;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;

    return float4(
        hsv2rgb(float3(
            frac((float)triIdx / 12.0f + t * 0.04f),
            0.9f,
            1.0f)),
        1);
}
)";


static const char* g_VertexArt_POC_TriangulatedTriangleToStar_Source = R"(
float PolygonRadius(float angle, float sides, float apothem)
{
    float sector = 6.283185307f / sides;
    float local = fmod(angle + sector * 0.5f, sector) - sector * 0.5f;
    return apothem / cos(local);
}

float2 TrianglePoint(float angle)
{
    return float2(cos(angle), sin(angle)) *
           PolygonRadius(angle, 3.0f, 0.48f);
}

float2 StarPoint(float angle, uint index)
{
    float radius =
        ((index & 1u) == 0u)
        ? 0.78f
        : 0.30f;

    return float2(cos(angle), sin(angle)) * radius;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float morph =
        0.5f + 0.5f * sin(t * 0.65f);

    float angle0 =
        (float)triIdx * 0.523598776f + t * 0.25f;

    float angle1 =
        (float)(triIdx + 1u) * 0.523598776f + t * 0.25f;

    float2 triangle0 =
        TrianglePoint(angle0);

    float2 triangle1 =
        TrianglePoint(angle1);

    float2 star0 =
        StarPoint(angle0, triIdx);

    float2 star1 =
        StarPoint(angle1, triIdx + 1u);

    float2 p1 =
        lerp(triangle0, star0, morph);

    float2 p2 =
        lerp(triangle1, star1, morph);

    float2 p =
        (vertIdx == 0u) ? float2(0, 0) :
        ((vertIdx == 1u) ? p1 : p2);

    float aspect = FX_Width / max(FX_Height, 1.0f);
    p.x /= aspect;

    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    float morph =
        0.5f + 0.5f * sin(t * 0.65f);

    return float4(
        hsv2rgb(float3(
            0.02f + morph * 0.15f,
            0.9f,
            1.0f)),
        1);
}
)";

// ============================================================================
// POC reference additions: topology, transforms, deformation, tessellation,
// correspondence, time functions and audio-reactive geometry.
// These are positive working examples. Comments document constraints such as
// aspect-ratio correction, winding order and avoiding degenerate triangles.
// ============================================================================

static const char* g_VertexArt_POC_TopologyTriangle_Source = R"(
// POC: minimal independent triangle.
// Topology: TRIANGLE. Exactly three vertices make one triangle.
// Keep the vertex order consistent to preserve winding.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint v = logicalIndex % 3u;
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    float2 p = float2(cos(a), sin(a)) * 0.55f;
    float aspect = FX_Width / max(FX_Height, 1.0f);
    p.x /= aspect;
    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(0.58f + 0.08f * sin(t), 0.8f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_TopologyTriangleFan_Source = R"(
// POC: canonical triangle fan.
// Logical vertex 0 is the shared centre. Vertices 1..7 form
// a closed hexagonal perimeter; the final perimeter vertex
// repeats the first perimeter position.
// TRI_FAN is internally expanded by VertexArt, so this ordering
// documents the convention expected by the renderer.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p;
    if (logicalIndex == 0u)
        p = float2(0, 0);
    else
    {
        float a = -1.5707963268f + ((float)(logicalIndex - 1u) / 6.0f) * 6.2831853072f;
        p = float2(cos(a), sin(a)) * 0.62f;
    }
    float aspect = FX_Width / max(FX_Height, 1.0f);
    p.x /= aspect;
    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(0.10f + t * 0.08f), 0.85f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_TopologyTriangleStrip_Source = R"(
// POC: canonical triangle strip.
// Four vertices form a square using two strip triangles.
// Vertex order is deliberately arranged for a valid strip.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p[4] = {
        float2(-0.55f, -0.55f),
        float2(-0.55f,  0.55f),
        float2( 0.55f, -0.55f),
        float2( 0.55f,  0.55f)
    };
    float2 q = p[min(logicalIndex, 3u)];
    float aspect = FX_Width / max(FX_Height, 1.0f);
    q.x /= aspect;
    return float4(q, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(0.32f + 0.08f * sin(t), 0.85f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_TopologyLine_Source = R"(
// POC: canonical line-list topology.
// Four vertices form two independent line segments.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p[4] = {
        float2(-0.7f, -0.35f),
        float2( 0.7f,  0.35f),
        float2(-0.7f,  0.35f),
        float2( 0.7f, -0.35f)
    };
    float2 q = p[min(logicalIndex, 3u)];
    float aspect = FX_Width / max(FX_Height, 1.0f);
    q.x /= aspect;
    return float4(q, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(1, 1, 1, 1);
}
)";


static const char* g_VertexArt_POC_TopologyLineStrip_Source = R"(
// POC: canonical line strip.
// Five vertices form one continuous zig-zag.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float x = -0.75f + (float)logicalIndex * 0.375f;
    float y = ((logicalIndex & 1u) == 0u) ? -0.35f : 0.35f;
    float2 p = float2(x, y);
    float aspect = FX_Width / max(FX_Height, 1.0f);
    p.x /= aspect;
    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t * 0.08f), 0.9f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_TopologyLineLoop_Source = R"(
// POC: canonical line loop.
// Four vertices form a closed square loop; the renderer connects
// the final vertex back to the first. Aspect ratio is corrected.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float a = -0.7853981634f + (float)logicalIndex * 1.5707963268f;
    float2 p = float2(cos(a), sin(a)) * 0.62f;
    float aspect = FX_Width / max(FX_Height, 1.0f);
    p.x /= aspect;
    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(1, 0.85f, 0.2f, 1);
}
)";


static const char* g_VertexArt_POC_TopologyPoints_Source = R"(
// POC: canonical points topology.
// Every vertex is independent. This is deliberately sparse so
// SV_VertexID-to-logical-vertex mapping is easy to inspect.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float a = (float)logicalIndex * 1.2566370614f + t * 0.4f;
    float r = 0.35f + 0.18f * sin(t + (float)logicalIndex);
    float2 p = float2(cos(a), sin(a)) * r;
    float aspect = FX_Width / max(FX_Height, 1.0f);
    p.x /= aspect;
    return float4(p, 0, 1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac((float)logicalIndex / max(vertexCount,1.0f) + t*0.1f), 0.9f, 1)), 1);
}
)";


static const char* g_VertexArt_POC_TriangleFanHexagon_Source = R"(
// POC: centre fan making a hexagon.
// Eight logical vertices: centre + six perimeter vertices + a
// repeated first perimeter vertex. This matches VertexArt's
// TRI_FAN emulation, which expands (0..N-1) into N-2 triangles.
// Perimeter winding is consistent and the final vertex closes it.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p;
    if (logicalIndex == 0u) p = float2(0,0);
    else
    {
        float a = -1.5707963268f + ((float)(logicalIndex - 1u) / 6.0f) * 6.2831853072f;
        p = float2(cos(a),sin(a)) * 0.58f;
    }
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(0.15f + 0.12f * sin(t),0.9f,1)),1);
}
)";


static const char* g_VertexArt_POC_TriangleFanOctagon_Source = R"(
// POC: centre fan making an octagon.
// Ten logical vertices: centre + eight perimeter vertices + a
// repeated first perimeter vertex. This produces eight triangles.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p;
    if (logicalIndex == 0u) p = float2(0,0);
    else
    {
        float a = -1.5707963268f + ((float)(logicalIndex - 1u) / 8.0f) * 6.2831853072f;
        p = float2(cos(a),sin(a)) * 0.58f;
    }
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(0.55f + 0.1f*sin(t),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_TriangleStripWave_Source = R"(
// POC: triangle strip with a time-varying top/bottom edge.
// The strip demonstrates shared vertices and alternating strip winding.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint column = logicalIndex / 2u;
    uint row = logicalIndex % 2u;
    float x = -0.85f + (float)column * 0.17f;
    float y = row == 0u
        ? -0.22f + 0.12f * sin(t * 2.0f + (float)column * 0.5f)
        :  0.22f + 0.12f * sin(t * 2.0f + (float)column * 0.5f);
    float2 p = float2(x,y);
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.05f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_TriangulatedHexagon_Source = R"(
// POC: six triangles forming a triangulated hexagon
// Independent triangle topology: each sector is emitted as its own
// centre triangle. The perimeter has 6 positions and every
// triangle uses the same winding order. Aspect ratio is corrected.
// This avoids degenerate triangles by keeping centre and perimeter
// vertices separated throughout the animation.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint v = logicalIndex % 3u;
    float a0 = -1.5707963268f + (float)triIdx * (6.2831853072f / 6.0f) + t*0.2f;
    float a1 = -1.5707963268f + (float)(triIdx + 1u) * (6.2831853072f / 6.0f) + t*0.2f;
    float r = 0.48f + 0.07f * sin(t*1.1f);
    float2 p = (v == 0u) ? float2(0,0) :
               ((v == 1u) ? float2(cos(a0),sin(a0))*r :
                             float2(cos(a1),sin(a1))*r);
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac((float)(float)logicalIndex/3.0f / max(vertexCount/3.0f,1.0f)+t*0.04f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_TriangulatedOctagon_Source = R"(
// POC: eight triangles forming a triangulated octagon
// Independent triangle topology: each sector is emitted as its own
// centre triangle. The perimeter has 8 positions and every
// triangle uses the same winding order. Aspect ratio is corrected.
// This avoids degenerate triangles by keeping centre and perimeter
// vertices separated throughout the animation.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint v = logicalIndex % 3u;
    float a0 = -1.5707963268f + (float)triIdx * (6.2831853072f / 8.0f) + t*0.2f;
    float a1 = -1.5707963268f + (float)(triIdx + 1u) * (6.2831853072f / 8.0f) + t*0.2f;
    float r = 0.48f + 0.07f * sin(t*1.1f);
    float2 p = (v == 0u) ? float2(0,0) :
               ((v == 1u) ? float2(cos(a0),sin(a0))*r :
                             float2(cos(a1),sin(a1))*r);
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac((float)(float)logicalIndex/3.0f / max(vertexCount/3.0f,1.0f)+t*0.04f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_RotateTriangleAroundCenter_Source = R"(
// POC: rotatetrianglearoundcenter.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float a=t*1.2f; p=float2(p.x*cos(a)-p.y*sin(a),p.x*sin(a)+p.y*cos(a));
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_RotateSquareAroundCenter_Source = R"(
// POC: rotate a square around its centre.
// Two independent triangles form the square. Winding remains CCW.
// Aspect ratio is corrected after the rotation.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint tri = logicalIndex / 3u;
    uint v = logicalIndex % 3u;

    float2 q[6] = {
        float2(-0.45f,-0.45f), float2( 0.45f,-0.45f), float2( 0.45f, 0.45f),
        float2(-0.45f,-0.45f), float2( 0.45f, 0.45f), float2(-0.45f, 0.45f)
    };

    float2 p = q[tri * 3u + v];
    float a = t * 0.9f;
    p = float2(p.x*cos(a)-p.y*sin(a), p.x*sin(a)+p.y*cos(a));

    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(0.32f + 0.08f*sin(t),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_RotateAroundMovingPivot_Source = R"(
// POC: rotatearoundmovingpivot.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float2 pivot=float2(0.22f*sin(t),0.16f*cos(t*0.7f)); float a=t*1.1f; p=pivot+float2((p.x-pivot.x)*cos(a)-(p.y-pivot.y)*sin(a),(p.x-pivot.x)*sin(a)+(p.y-pivot.y)*cos(a));
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_NonUniformScale_Source = R"(
// POC: nonuniformscale.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float sx=0.65f+0.35f*sin(t); float sy=0.65f+0.35f*cos(t); p*=float2(sx,sy);
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_ScaleFromCenter_Source = R"(
// POC: scalefromcenter.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float s=0.45f+0.45f*(0.5f+0.5f*sin(t*1.8f)); p*=s;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_ScaleFromMovingPivot_Source = R"(
// POC: scalefrommovingpivot.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float2 pivot=float2(0.2f*sin(t),0.15f*cos(t)); float s=0.55f+0.35f*sin(t); p=pivot+(p-pivot)*s;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_MoveHorizontal_Source = R"(
// POC: movehorizontal.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    p.x+=0.55f*sin(t*0.8f);
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_MoveVertical_Source = R"(
// POC: movevertical.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    p.y+=0.55f*sin(t*0.8f);
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_MoveInCircle_Source = R"(
// POC: moveincircle.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float2 c=float2(cos(t)*0.45f,sin(t)*0.45f); p+=c;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_MoveAlongSineWave_Source = R"(
// POC: movealongsinewave.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    p.x+=0.55f*sin(t); p.y+=0.25f*sin(t*1.7f);
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_RotateAndScale_Source = R"(
// POC: rotateandscale.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float a=t; float s=0.45f+0.35f*sin(t*1.5f); p*=s; p=float2(p.x*cos(a)-p.y*sin(a),p.x*sin(a)+p.y*cos(a));
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_RadialVertexWave_Source = R"(
// POC: radialvertexwave.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float r=1.0f+0.28f*sin(t*2.0f+(float)(logicalIndex%3u)*2.094f); p*=r;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_SineWaveAcrossVertices_Source = R"(
// POC: sinewaveacrossvertices.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    p.y+=0.24f*sin(t*2.0f+(float)logicalIndex*1.7f);
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_RadialPulsePerVertex_Source = R"(
// POC: radialpulsepervertex.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float r=0.55f+0.35f*sin(t*2.2f+(float)logicalIndex); p*=r;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_AlternatingVertexExpansion_Source = R"(
// POC: alternatingvertexexpansion.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    p*=((logicalIndex&1u)==0u)?(0.65f+0.35f*sin(t)):(1.0f+0.2f*sin(t));
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_OuterVerticesOscillate_Source = R"(
// POC: outerverticesoscillate.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    p*=1.0f+0.25f*sin(t*1.7f+(float)logicalIndex*2.1f);
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_EveryOtherVertexMoves_Source = R"(
// POC: everyothervertexmoves.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    if ((logicalIndex&1u)==0u) p.y+=0.25f*sin(t*2.0f);
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_TwoRingPolygon_Source = R"(
// POC: two concentric polygon rings joined by quads.
// The annulus is tessellated into six quads, each split into two
// CCW triangles. Inner and outer rings remain separated, avoiding
// degenerate triangles. Aspect ratio is corrected at the end.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint tri = logicalIndex / 3u;
    uint v = logicalIndex % 3u;
    uint seg = tri / 2u;
    uint half = tri % 2u;
    float a0 = (float)seg * 1.0471975512f + t*0.15f;
    float a1 = (float)(seg+1u) * 1.0471975512f + t*0.15f;
    float outer=0.62f; float inner=0.30f;
    
    float2 o0=float2(cos(a0),sin(a0))*outer;
    float2 o1=float2(cos(a1),sin(a1))*outer;
    float2 i0=float2(cos(a0),sin(a0))*inner;
    float2 i1=float2(cos(a1),sin(a1))*inner;

    float2 p;
    if (half==0u)
        p=(v==0u)?o0:((v==1u)?o1:i1);
    else
        p=(v==0u)?o0:((v==1u)?i1:i0);

    float aspect=FX_Width/max(FX_Height,1.0f);
    p.x/=aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac((float)(logicalIndex/3u)/12.0f+t*0.04f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_TwoRingHexagon_Source = R"(
// POC: two concentric hexagonal rings joined by triangles.
// The annulus is tessellated into six quads, each split into two
// CCW triangles. Inner and outer rings remain separated, avoiding
// degenerate triangles. Aspect ratio is corrected at the end.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint tri = logicalIndex / 3u;
    uint v = logicalIndex % 3u;
    uint seg = tri / 2u;
    uint half = tri % 2u;
    float a0 = (float)seg * 1.0471975512f + t*0.15f;
    float a1 = (float)(seg+1u) * 1.0471975512f + t*0.15f;
    float outer=0.62f; float inner=0.30f;
    
    float2 o0=float2(cos(a0),sin(a0))*outer;
    float2 o1=float2(cos(a1),sin(a1))*outer;
    float2 i0=float2(cos(a0),sin(a0))*inner;
    float2 i1=float2(cos(a1),sin(a1))*inner;

    float2 p;
    if (half==0u)
        p=(v==0u)?o0:((v==1u)?o1:i1);
    else
        p=(v==0u)?o0:((v==1u)?i1:i0);

    float aspect=FX_Width/max(FX_Height,1.0f);
    p.x/=aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac((float)(logicalIndex/3u)/12.0f+t*0.04f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_ConcentricTriangles_Source = R"(
// POC: a pair of concentric triangular rings.
// The annulus is tessellated into six quads, each split into two
// CCW triangles. Inner and outer rings remain separated, avoiding
// degenerate triangles. Aspect ratio is corrected at the end.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint tri = logicalIndex / 3u;
    uint v = logicalIndex % 3u;
    uint seg = tri / 2u;
    uint half = tri % 2u;
    float a0 = (float)seg * 1.0471975512f + t*0.15f;
    float a1 = (float)(seg+1u) * 1.0471975512f + t*0.15f;
    float outer=0.62f; float inner=0.30f;
    
    float2 o0=float2(cos(a0),sin(a0))*outer;
    float2 o1=float2(cos(a1),sin(a1))*outer;
    float2 i0=float2(cos(a0),sin(a0))*inner;
    float2 i1=float2(cos(a1),sin(a1))*inner;

    float2 p;
    if (half==0u)
        p=(v==0u)?o0:((v==1u)?o1:i1);
    else
        p=(v==0u)?o0:((v==1u)?i1:i0);

    float aspect=FX_Width/max(FX_Height,1.0f);
    p.x/=aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac((float)(logicalIndex/3u)/12.0f+t*0.04f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_RingExpansion_Source = R"(
// POC: a ring whose outer radius expands and contracts.
// The annulus is tessellated into six quads, each split into two
// CCW triangles. Inner and outer rings remain separated, avoiding
// degenerate triangles. Aspect ratio is corrected at the end.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint tri = logicalIndex / 3u;
    uint v = logicalIndex % 3u;
    uint seg = tri / 2u;
    uint half = tri % 2u;
    float a0 = (float)seg * 1.0471975512f + t*0.15f;
    float a1 = (float)(seg+1u) * 1.0471975512f + t*0.15f;
    float outer = 0.58f + 0.14f*sin(t*1.4f); float inner = 0.30f;
    
    float2 o0=float2(cos(a0),sin(a0))*outer;
    float2 o1=float2(cos(a1),sin(a1))*outer;
    float2 i0=float2(cos(a0),sin(a0))*inner;
    float2 i1=float2(cos(a1),sin(a1))*inner;

    float2 p;
    if (half==0u)
        p=(v==0u)?o0:((v==1u)?o1:i1);
    else
        p=(v==0u)?o0:((v==1u)?i1:i0);

    float aspect=FX_Width/max(FX_Height,1.0f);
    p.x/=aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac((float)(logicalIndex/3u)/12.0f+t*0.04f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_RingCollapse_Source = R"(
// POC: a ring that collapses toward its inner radius.
// The annulus is tessellated into six quads, each split into two
// CCW triangles. Inner and outer rings remain separated, avoiding
// degenerate triangles. Aspect ratio is corrected at the end.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint tri = logicalIndex / 3u;
    uint v = logicalIndex % 3u;
    uint seg = tri / 2u;
    uint half = tri % 2u;
    float a0 = (float)seg * 1.0471975512f + t*0.15f;
    float a1 = (float)(seg+1u) * 1.0471975512f + t*0.15f;
    float outer = lerp(0.32f,0.62f,0.5f+0.5f*sin(t*1.1f)); float inner = 0.25f;
    
    float2 o0=float2(cos(a0),sin(a0))*outer;
    float2 o1=float2(cos(a1),sin(a1))*outer;
    float2 i0=float2(cos(a0),sin(a0))*inner;
    float2 i1=float2(cos(a1),sin(a1))*inner;

    float2 p;
    if (half==0u)
        p=(v==0u)?o0:((v==1u)?o1:i1);
    else
        p=(v==0u)?o0:((v==1u)?i1:i0);

    float aspect=FX_Width/max(FX_Height,1.0f);
    p.x/=aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac((float)(logicalIndex/3u)/12.0f+t*0.04f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_RingMorph_Source = R"(
// POC: a ring whose inner/outer relationship morphs over time.
// The annulus is tessellated into six quads, each split into two
// CCW triangles. Inner and outer rings remain separated, avoiding
// degenerate triangles. Aspect ratio is corrected at the end.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint tri = logicalIndex / 3u;
    uint v = logicalIndex % 3u;
    uint seg = tri / 2u;
    uint half = tri % 2u;
    float a0 = (float)seg * 1.0471975512f + t*0.15f;
    float a1 = (float)(seg+1u) * 1.0471975512f + t*0.15f;
    float m=0.5f+0.5f*sin(t); float outer=lerp(0.48f,0.68f,m); float inner=lerp(0.18f,0.38f,m);
    
    float2 o0=float2(cos(a0),sin(a0))*outer;
    float2 o1=float2(cos(a1),sin(a1))*outer;
    float2 i0=float2(cos(a0),sin(a0))*inner;
    float2 i1=float2(cos(a1),sin(a1))*inner;

    float2 p;
    if (half==0u)
        p=(v==0u)?o0:((v==1u)?o1:i1);
    else
        p=(v==0u)?o0:((v==1u)?i1:i0);

    float aspect=FX_Width/max(FX_Height,1.0f);
    p.x/=aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac((float)(logicalIndex/3u)/12.0f+t*0.04f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_RingTwist_Source = R"(
// POC: a ring whose outer vertices twist relative to the inner ring.
// The annulus is tessellated into six quads, each split into two
// CCW triangles. Inner and outer rings remain separated, avoiding
// degenerate triangles. Aspect ratio is corrected at the end.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint tri = logicalIndex / 3u;
    uint v = logicalIndex % 3u;
    uint seg = tri / 2u;
    uint half = tri % 2u;
    float a0 = (float)seg * 1.0471975512f + t*0.15f;
    float a1 = (float)(seg+1u) * 1.0471975512f + t*0.15f;
    float outer=0.62f; float inner=0.30f; float outerTwist=t*0.8f;
    a0 += outerTwist; a1 += outerTwist;
    float2 o0=float2(cos(a0),sin(a0))*outer;
    float2 o1=float2(cos(a1),sin(a1))*outer;
    float2 i0=float2(cos(a0),sin(a0))*inner;
    float2 i1=float2(cos(a1),sin(a1))*inner;

    float2 p;
    if (half==0u)
        p=(v==0u)?o0:((v==1u)?o1:i1);
    else
        p=(v==0u)?o0:((v==1u)?i1:i0);

    float aspect=FX_Width/max(FX_Height,1.0f);
    p.x/=aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac((float)(logicalIndex/3u)/12.0f+t*0.04f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_RingWave_Source = R"(
// POC: a ring with a travelling radial wave on the outer vertices.
// The annulus is tessellated into six quads, each split into two
// CCW triangles. Inner and outer rings remain separated, avoiding
// degenerate triangles. Aspect ratio is corrected at the end.
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint tri = logicalIndex / 3u;
    uint v = logicalIndex % 3u;
    uint seg = tri / 2u;
    uint half = tri % 2u;
    float a0 = (float)seg * 1.0471975512f + t*0.15f;
    float a1 = (float)(seg+1u) * 1.0471975512f + t*0.15f;
    float outer=0.56f+0.12f*sin(t*2.0f+(float)seg); float inner=0.28f;
    
    float2 o0=float2(cos(a0),sin(a0))*outer;
    float2 o1=float2(cos(a1),sin(a1))*outer;
    float2 i0=float2(cos(a0),sin(a0))*inner;
    float2 i1=float2(cos(a1),sin(a1))*inner;

    float2 p;
    if (half==0u)
        p=(v==0u)?o0:((v==1u)?o1:i1);
    else
        p=(v==0u)?o0:((v==1u)?i1:i0);

    float aspect=FX_Width/max(FX_Height,1.0f);
    p.x/=aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac((float)(logicalIndex/3u)/12.0f+t*0.04f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_SameVertexCountMorph_Source = R"(
// POC: samevertexcountmorph.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float m=0.5f+0.5f*sin(t);
float a=-1.5707963f+(float)(logicalIndex%3u)*2.0943951f;
float2 q=float2(cos(a),sin(a))*lerp(0.42f,0.68f,m); p=q;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_PerimeterVertexCorrespondence_Source = R"(
// POC: perimetervertexcorrespondence.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float m=0.5f+0.5f*sin(t);
float a=-1.5707963f+(float)(logicalIndex%3u)*2.0943951f;
float r=lerp(0.42f,0.55f+0.12f*cos(a*3.0f),m); p=float2(cos(a),sin(a))*r;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_OuterRingMorph_Source = R"(
// POC: outerringmorph.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float m=0.5f+0.5f*sin(t);
float a=-1.5707963f+(float)(logicalIndex%3u)*2.0943951f;
float r=lerp(0.38f,0.68f,m); p=float2(cos(a),sin(a))*r;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_TriangleToHexagonMorph_Source = R"(
// POC: triangle-to-hexagon morph with explicit six-sector correspondence.
// The triangle and hexagon share the same six perimeter samples: the
// triangle is represented by its polygon boundary at those angles.
// Six independent centre triangles remain valid throughout the morph.
float PolygonRadius(float angle, float sides, float apothem)
{
    float sector=6.2831853072f/sides;
    float local=float local=angle-floor(angle/sector+0.5f)*sector;;
    return apothem/cos(local);
}
float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint tri=logicalIndex/3u, v=logicalIndex%3u;
    float m=0.5f+0.5f*sin(t*0.8f);
    float a0=-1.5707963268f+(float)tri*1.0471975512f;
    float a1=-1.5707963268f+(float)(tri+1u)*1.0471975512f;
    float r0=lerp(PolygonRadius(a0,3.0f,0.46f),PolygonRadius(a0,6.0f,0.46f),m);
    float r1=lerp(PolygonRadius(a1,3.0f,0.46f),PolygonRadius(a1,6.0f,0.46f),m);
    float2 p=(v==0u)?float2(0,0):((v==1u)?float2(cos(a0),sin(a0))*r0:float2(cos(a1),sin(a1))*r1);
    float aspect=FX_Width/max(FX_Height,1.0f);
    p.x/=aspect;
    return float4(p,0,1);
}
float4 GetColor(uint logicalIndex,float vertexCount,float t)
{
    return float4(hsv2rgb(float3(0.12f+0.1f*sin(t),0.9f,1)),1);
}
)";


static const char* g_VertexArt_POC_SquareToStarMorph_Source = R"(
// POC: square-to-four-point-star morph.
// Eight perimeter samples are used so each square side/corner has a
// corresponding star sample. The centre fan remains non-degenerate.
float PolygonRadius(float angle,float sides,float apothem)
{
    float sector=6.2831853072f/sides;
    float local=float local=angle-floor(angle/sector+0.5f)*sector;;
    return apothem/cos(local);
}
float4 GetPosition(uint logicalIndex,uint vertexCount,float t)
{
    uint tri=logicalIndex/3u,v=logicalIndex%3u;
    float m=0.5f+0.5f*sin(t*0.85f);
    float a0=-1.5707963268f+(float)tri*0.7853981634f;
    float a1=-1.5707963268f+(float)(tri+1u)*0.7853981634f;
    uint i0=tri,i1=tri+1u;
    float sr0=((i0&1u)==0u)?0.72f:0.30f;
    float sr1=((i1&1u)==0u)?0.72f:0.30f;
    float r0=lerp(PolygonRadius(a0,4.0f,0.46f),sr0,m);
    float r1=lerp(PolygonRadius(a1,4.0f,0.46f),sr1,m);
    float2 p=(v==0u)?float2(0,0):((v==1u)?float2(cos(a0),sin(a0))*r0:float2(cos(a1),sin(a1))*r1);
    float aspect=FX_Width/max(FX_Height,1.0f);
    p.x/=aspect;
    return float4(p,0,1);
}
float4 GetColor(uint logicalIndex,float vertexCount,float t)
{
    return float4(hsv2rgb(float3(0.85f+0.08f*sin(t),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_HexagonToGearMorph_Source = R"(
// POC: hexagon-to-six-tooth-gear morph.
// Twelve perimeter samples provide six outer/inner gear pairs.
// All triangles remain CCW and the centre remains separated from
// the perimeter, preventing degenerate triangles.
float PolygonRadius(float angle,float sides,float apothem)
{
    float sector=6.2831853072f/sides;
    float local=float local=angle-floor(angle/sector+0.5f)*sector;;
    return apothem/cos(local);
}
float4 GetPosition(uint logicalIndex,uint vertexCount,float t)
{
    uint tri=logicalIndex/3u,v=logicalIndex%3u;
    float m=0.5f+0.5f*sin(t*0.9f);
    float a0=(float)tri*0.5235987756f+t*0.15f;
    float a1=(float)(tri+1u)*0.5235987756f+t*0.15f;
    float r0=lerp(PolygonRadius(a0,6.0f,0.46f),((tri&1u)==0u)?0.68f:0.38f,m);
    float r1=lerp(PolygonRadius(a1,6.0f,0.46f),(((tri+1u)&1u)==0u)?0.68f:0.38f,m);
    float2 p=(v==0u)?float2(0,0):((v==1u)?float2(cos(a0),sin(a0))*r0:float2(cos(a1),sin(a1))*r1);
    float aspect=FX_Width/max(FX_Height,1.0f);
    p.x/=aspect;
    return float4(p,0,1);
}
float4 GetColor(uint logicalIndex,float vertexCount,float t)
{
    return float4(hsv2rgb(float3(frac(0.12f+(float)(logicalIndex/3u)/12.0f+t*0.03f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_SafeTriangleMorph_Source = R"(
// POC: safetrianglemorph.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float m=0.5f+0.5f*sin(t);
float a=-1.5707963f+(float)(logicalIndex%3u)*2.0943951f;
float r=lerp(0.38f,0.58f,m); p=float2(cos(a),sin(a))*r;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_SafePolygonMorph_Source = R"(
// POC: topology-safe polygon morph.
// Eight independent centre triangles share a stable perimeter ordering.
// Radius stays bounded away from zero so triangles remain non-degenerate.
// Aspect ratio is corrected before the final clip-space position.

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    uint triIdx = logicalIndex / 3u;
    uint vertIdx = logicalIndex % 3u;

    float morph =
        0.5f + 0.5f * sin(t * 0.7f);

    float angle0 =
        -1.5707963268f +
        (float)triIdx * 0.7853981634f;

    float angle1 =
        -1.5707963268f +
        (float)(triIdx + 1u) * 0.7853981634f;

    float radius0 =
        0.44f +
        0.10f * morph *
        (0.5f + 0.5f * cos(angle0 * 3.0f));

    float radius1 =
        0.44f +
        0.10f * morph *
        (0.5f + 0.5f * cos(angle1 * 3.0f));

    float2 p0 =
        float2(cos(angle0), sin(angle0)) * radius0;

    float2 p1 =
        float2(cos(angle1), sin(angle1)) * radius1;

    float2 p;

    if (vertIdx == 0u)
        p = float2(0.0f, 0.0f);
    else if (vertIdx == 1u)
        p = p0;
    else
        p = p1;

    float aspect =
        FX_Width / max(FX_Height, 1.0f);

    p.x /= aspect;

    return float4(p, 0.0f, 1.0f);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(
        hsv2rgb(
            float3(
                0.18f + 0.12f * sin(t),
                0.85f,
                1.0f
            )
        ),
        1.0f
    );
}
)";


static const char* g_VertexArt_POC_LinearTimeRotation_Source = R"(
// POC: lineartimerotation.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float a=fmod(t*0.9f,6.2831853f); p=float2(p.x*cos(a)-p.y*sin(a),p.x*sin(a)+p.y*cos(a));
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_SinePulse_Source = R"(
// POC: sinepulse.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float s=0.5f+0.5f*sin(t*2.0f); p*=0.35f+0.5f*s;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_SmoothPulse_Source = R"(
// POC: smoothpulse.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float s=0.5f+0.5f*sin(t*1.5f); s=s*s*(3.0f-2.0f*s); p*=0.35f+0.55f*s;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_TriangleWaveMotion_Source = R"(
// POC: trianglewavemotion.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float x=abs(frac(t*0.35f)*2.0f-1.0f); p.x+=lerp(-0.55f,0.55f,x);
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_SawtoothMotion_Source = R"(
// POC: sawtoothmotion.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float x=frac(t*0.35f); p.x+=lerp(-0.55f,0.55f,x);
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_PingPongScale_Source = R"(
// POC: pingpongscale.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float x=abs(frac(t*0.4f)*2.0f-1.0f); p*=0.35f+0.55f*x;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_PeriodicMorph_Source = R"(
// POC: periodicmorph.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float m=0.5f+0.5f*sin(t*1.2f); p*=lerp(0.45f,0.8f,m);
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_PhaseOffsetVertices_Source = R"(
// POC: phaseoffsetvertices.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float s=0.5f+0.5f*sin(t*2.0f+(float)logicalIndex*1.5f); p*=0.4f+0.45f*s;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(t*0.08f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_AudioScale_Source = R"(
// POC: audioscale.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float s=0.35f+0.55f*saturate(FX_AudioLevel); p*=s;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(0.55f + FX_AudioLevel*0.2f + t*0.05f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_AudioLevelPulse_Source = R"(
// POC: audiopulse.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float s=0.35f+0.5f*saturate(FX_AudioLevel); p*=s;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(0.55f + FX_AudioLevel*0.2f + t*0.05f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_AudioRadialExpansion_Source = R"(
// POC: audioradialexpansion.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float s=0.45f+0.65f*saturate(FX_AudioLevel); p*=s;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(0.55f + FX_AudioLevel*0.2f + t*0.05f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_AudioVertexWave_Source = R"(
// POC: audiovertexwave.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float s=0.5f+0.35f*sin(t*2.0f+(float)logicalIndex*1.7f)*saturate(FX_AudioLevel); p*=s;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(0.55f + FX_AudioLevel*0.2f + t*0.05f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_AudioRotation_Source = R"(
// POC: audiorotation.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float a=t*(0.4f+2.0f*saturate(FX_AudioLevel)); p=float2(p.x*cos(a)-p.y*sin(a),p.x*sin(a)+p.y*cos(a));
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(0.55f + FX_AudioLevel*0.2f + t*0.05f),0.85f,1)),1);
}
)";


static const char* g_VertexArt_POC_AudioShapeMorph_Source = R"(
// POC: audioshapemorph.
// Demonstrates a positive, working geometric transformation.
// Aspect ratio is corrected before the final clip-space position.
float2 BasePoint(uint v, float t)
{
    float a = -1.5707963268f + (float)v * 2.0943951024f;
    return float2(cos(a),sin(a)) * 0.42f;
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
    float2 p = BasePoint(logicalIndex % 3u,t);
    float m=saturate(FX_AudioLevel); float r=0.35f+0.35f*m*cos((float)(logicalIndex%3u)*3.0f); p=normalize(p)*r;
    float aspect = FX_Width / max(FX_Height,1.0f);
    p.x /= aspect;
    return float4(p,0,1);
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
    return float4(hsv2rgb(float3(frac(0.55f + FX_AudioLevel*0.2f + t*0.05f),0.85f,1)),1);
}
)";


static const VertexArtShaderDef g_VertexArtShaders[] = {
    { L"Spiral",				g_VertexArt_Spiral_Source,				VERTEXART_TOPOLOGY_POINTS,		1000,	0,		0,		0,		0,		0,		0	},
    { L"Grid",					g_VertexArt_Grid_Source,				VERTEXART_TOPOLOGY_POINTS,		2500,	0,		0,		0,		0,		0,		0	},
    { L"Circle Groups",			g_VertexArt_CircleGroups_Source,		VERTEXART_TOPOLOGY_POINTS,		18432,	0,		0,		0,		0,		0,		0	},
    { L"Radial Burst",			g_VertexArt_RadialBurst_Source,			VERTEXART_TOPOLOGY_LINE_LOOP,	200,	0,		0,		0,		0,		0,		0	},
    { L"discus",				g_VertexArt_Discus_Source,				VERTEXART_TOPOLOGY_POINTS,		100000,	255,	55,		255,	160,	0,		240	},
    { L"discus2",				g_VertexArt_Discus2_Source,				VERTEXART_TOPOLOGY_TRIANGLE,	100000,	255,	255,	255,	255,	0,		240	},
    { L"sput",					g_VertexArt_Sput_Source,				VERTEXART_TOPOLOGY_TRIANGLE,	30720,	255,	38,		0,		6,		240,	20	},
    { L"sput2",					g_VertexArt_Sput_Source2,				VERTEXART_TOPOLOGY_TRIANGLE,	30720,	255,	38,		0,		6,		240,	20	},
    { L"splot",					g_VertexArt_Splot_Source,				VERTEXART_TOPOLOGY_TRIANGLE,	99840,	255,	38,		3,		6,		240,	20	},
    { L"splot2",				g_VertexArt_Splot_Source2,				VERTEXART_TOPOLOGY_TRIANGLE,	99840,	255,	38,		3,		6,		240,	20	},
    { L"Lotus Lines",			g_VertexArt_LotusLines_Source,			VERTEXART_TOPOLOGY_LINE,		40000,	0,		0,		0,		0,		0,		0	},
    { L"dot art",				g_VertexArt_DotArt_Source,				VERTEXART_TOPOLOGY_TRIANGLE,	100000,	255,	255,	255,	0,		0,		240	},
    { L"dot art2",				g_VertexArt_DotArt_Source2,				VERTEXART_TOPOLOGY_TRIANGLE,	100000,	255,	255,	0,		0,		0,		240	},
    { L"RED HEXDROPS 5",		g_VertexArt_RedHexdrops5_Source,		VERTEXART_TOPOLOGY_TRIANGLE,	432,	255,	0,		0,		0,		0,		240	},
    { L"WOOZY",					g_VertexArt_Woozy_Source,				VERTEXART_TOPOLOGY_TRIANGLE,	13001,	0,		0,		0,		6,		240,	20	},
    { L"EQ Blocks",				g_VertexArt_EQBlocks_Source,			VERTEXART_TOPOLOGY_TRIANGLE,	9216,	255,	0,		0,		0,		0,		240	},
    { L"Polygons & Pikachus",	g_VertexArt_PolygonsAndPikachus_Source,	VERTEXART_TOPOLOGY_POINTS,		100000,	255,	0,		0,		0,		0,		240	},
    { L"dotto-chouhoukei",		g_VertexArt_DottoChouhoukei_Source,		VERTEXART_TOPOLOGY_POINTS,		100000,	255,	0,		0,		0,		0,		240	},
    { L"eyeballs",				g_VertexArt_Eyeballs_Source,			VERTEXART_TOPOLOGY_TRIANGLE,	28800,	64,		255,	0,		0,		0,		240	},
    { L"eyeballs2",				g_VertexArt_Eyeballs_Source2,			VERTEXART_TOPOLOGY_TRIANGLE,	14400,	255,	64,		8,		0,		0,		240	},
    { L"infinite_zoom2",		g_VertexArt_InfiniteZoom_Source2,		VERTEXART_TOPOLOGY_LINE,		99840,	0,		0,		0,		0,		0,		0	},
    { L"rotating_cubes",		g_VertexArt_RotatingCubes_Source,		VERTEXART_TOPOLOGY_TRIANGLE,	864,	0,		0,		0,		0,		0,		0	},
    { L"rolling_triangles",		g_VertexArt_RollingTriangles_Source,	VERTEXART_TOPOLOGY_TRIANGLE,	99840,	0,		0,		0,		0,		0,		0	},
    { L"black_yellow_grid",		g_VertexArt_BlackYellowGrid_Source,		VERTEXART_TOPOLOGY_TRIANGLE,	288,	0,		0,		0,		0,		0,		0	},
    { L"negative_space2",		g_VertexArt_NegativeSpace_Source2,		VERTEXART_TOPOLOGY_TRIANGLE,	576,	0,		0,		0,		0,		0,		0	},
    { L"negative_space3",		g_VertexArt_NegativeSpace_Source3,		VERTEXART_TOPOLOGY_TRIANGLE,	846,	0,		0,		0,		0,		0,		0	},
    { L"negative_space",		g_VertexArt_NegativeSpace_Source,		VERTEXART_TOPOLOGY_TRIANGLE,	450,	0,		0,		0,		0,		0,		0	},
    { L"infinite_zoom",			g_VertexArt_InfiniteZoom_Source,		VERTEXART_TOPOLOGY_TRIANGLE,	144,	0,		0,		0,		0,		0,		0	},
    { L"Equilateral_Spidron",	g_VertexArt_Equilateral_Spidron_Source,	VERTEXART_TOPOLOGY_TRIANGLE,	48,		0,		0,		0,		0,		0,		0	},
    { L"Dumb_Snowflake",		g_VertexArt_Dumb_Snowflake_Source,		VERTEXART_TOPOLOGY_TRIANGLE,	180,	0,		0,		0,		0,		0,		0 },



    { L"POC_WaveField",                  g_VertexArt_POC_WaveField_Source,                  VERTEXART_TOPOLOGY_POINTS,       2500, 0, 0, 0, 0, 0, 0 },
    { L"POC_Ripple",                     g_VertexArt_POC_Ripple_Source,                     VERTEXART_TOPOLOGY_LINE_LOOP,    2000, 0, 0, 0, 0, 0, 0 },
    { L"POC_Lissajous",                  g_VertexArt_POC_Lissajous_Source,                  VERTEXART_TOPOLOGY_LINE_STRIP,   4000, 0, 0, 0, 0, 0, 0 },
    { L"POC_Starburst",                  g_VertexArt_POC_Starburst_Source,                  VERTEXART_TOPOLOGY_LINE_LOOP,    1000, 0, 0, 0, 0, 0, 0 },
    { L"POC_Orbitals",                   g_VertexArt_POC_Orbitals_Source,                   VERTEXART_TOPOLOGY_LINE_STRIP,   4000, 0, 0, 0, 0, 0, 0 },
    { L"POC_SpiralGalaxy",               g_VertexArt_POC_SpiralGalaxy_Source,               VERTEXART_TOPOLOGY_POINTS,       10000, 0, 0, 0, 0, 0, 0 },
    { L"POC_Helix",                      g_VertexArt_POC_Helix_Source,                      VERTEXART_TOPOLOGY_LINE_STRIP,   5000, 0, 0, 0, 0, 0, 0 },
    { L"POC_Vortex",                     g_VertexArt_POC_Vortex_Source,                     VERTEXART_TOPOLOGY_POINTS,       12000, 0, 0, 0, 0, 0, 0 },
    { L"POC_Flower",                     g_VertexArt_POC_Flower_Source,                     VERTEXART_TOPOLOGY_LINE_LOOP,    2000, 0, 0, 0, 0, 0, 0 },
    { L"POC_SineTunnel",                 g_VertexArt_POC_SineTunnel_Source,                 VERTEXART_TOPOLOGY_LINE_STRIP,   6000, 0, 0, 0, 0, 0, 0 },
    { L"POC_SphereCloud",                g_VertexArt_POC_SphereCloud_Source,                VERTEXART_TOPOLOGY_POINTS,       12000, 0, 0, 0, 0, 0, 0 },
    { L"POC_Torus",                      g_VertexArt_POC_Torus_Source,                      VERTEXART_TOPOLOGY_POINTS,       4096, 0, 0, 0, 0, 0, 0 },
    { L"POC_ConcentricCircles",          g_VertexArt_POC_ConcentricCircles_Source,          VERTEXART_TOPOLOGY_LINE_LOOP,    4000, 0, 0, 0, 0, 0, 0 },
    { L"POC_Cloth",                      g_VertexArt_POC_Cloth_Source,                      VERTEXART_TOPOLOGY_POINTS,       4096, 0, 0, 0, 0, 0, 0 },
    { L"POC_Radar",                      g_VertexArt_POC_Radar_Source,                      VERTEXART_TOPOLOGY_LINE_LOOP,    1000, 0, 0, 0, 0, 0, 0 },
    { L"POC_Kaleidoscope",               g_VertexArt_POC_Kaleidoscope_Source,               VERTEXART_TOPOLOGY_LINE_STRIP,   6000, 0, 0, 0, 0, 0, 0 },
    { L"POC_DNA",                        g_VertexArt_POC_DNA_Source,                        VERTEXART_TOPOLOGY_LINE_STRIP,   4000, 0, 0, 0, 0, 0, 0 },
    { L"POC_RainbowWave",                g_VertexArt_POC_RainbowWave_Source,                VERTEXART_TOPOLOGY_LINE_STRIP,   4000, 0, 0, 0, 0, 0, 0 },
    { L"POC_AudioPulse",                 g_VertexArt_POC_AudioPulse_Source,                 VERTEXART_TOPOLOGY_LINE_LOOP,    2000, 0, 0, 0, 0, 0, 0 },
    { L"POC_Starfield",                  g_VertexArt_POC_Starfield_Source,                  VERTEXART_TOPOLOGY_POINTS,       10000, 0, 0, 0, 0, 0, 0 },
    { L"POC_PlasmaRing",                 g_VertexArt_POC_PlasmaRing_Source,                 VERTEXART_TOPOLOGY_LINE_LOOP,    3000, 0, 0, 0, 0, 0, 0 },
    { L"POC_DoubleSpiral",               g_VertexArt_POC_DoubleSpiral_Source,               VERTEXART_TOPOLOGY_LINE_STRIP,   5000, 0, 0, 0, 0, 0, 0 },
    { L"POC_PulseSphere",                g_VertexArt_POC_PulseSphere_Source,                VERTEXART_TOPOLOGY_POINTS,       10000, 0, 0, 0, 0, 0, 0 },
    { L"POC_TwistedGrid",                g_VertexArt_POC_TwistedGrid_Source,                VERTEXART_TOPOLOGY_POINTS,       4096, 0, 0, 0, 0, 0, 0 },
    { L"POC_Firework",                   g_VertexArt_POC_Firework_Source,                   VERTEXART_TOPOLOGY_POINTS,       8000, 0, 0, 0, 0, 0, 0 },
    { L"POC_Sonar",                      g_VertexArt_POC_Sonar_Source,                      VERTEXART_TOPOLOGY_LINE_LOOP,    2000, 0, 0, 0, 0, 0, 0 },

    { L"POC_TrianglePulse",              g_VertexArt_POC_TrianglePulse_Source,              VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleExpandContract",     g_VertexArt_POC_TriangleExpandContract_Source,     VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleRotateAndScale",     g_VertexArt_POC_TriangleRotateAndScale_Source,     VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleSquashStretch",      g_VertexArt_POC_TriangleSquashStretch_Source,      VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleShear",              g_VertexArt_POC_TriangleShear_Source,              VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleTwist",              g_VertexArt_POC_TriangleTwist_Source,              VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleOrbitVertices",      g_VertexArt_POC_TriangleOrbitVertices_Source,      VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleBreathe",            g_VertexArt_POC_TriangleBreathe_Source,            VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleMelt",               g_VertexArt_POC_TriangleMelt_Source,               VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleFold",               g_VertexArt_POC_TriangleFold_Source,               VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleMorphToDiamond",     g_VertexArt_POC_TriangleMorphToDiamond_Source,     VERTEXART_TOPOLOGY_TRIANGLE,     6,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleWaveVertices",       g_VertexArt_POC_TriangleWaveVertices_Source,       VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleHeartbeat",           g_VertexArt_POC_TriangleHeartbeat_Source,          VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleSpinPulse",           g_VertexArt_POC_TriangleSpinPulse_Source,          VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleWobble",              g_VertexArt_POC_TriangleWobble_Source,             VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleBend",                g_VertexArt_POC_TriangleBend_Source,               VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleExplodeContract",     g_VertexArt_POC_TriangleExplodeContract_Source,    VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleRiseFall",            g_VertexArt_POC_TriangleRiseFall_Source,           VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleMorphSquircle",       g_VertexArt_POC_TriangleMorphSquircle_Source,      VERTEXART_TOPOLOGY_TRIANGLE,     3,    0, 0, 0, 0, 0, 0 },

    { L"POC_TrianglesFormRotatingHexagon",    g_VertexArt_POC_TrianglesFormRotatingHexagon_Source,    VERTEXART_TOPOLOGY_TRIANGLE, 18,   0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesExpandIntoHexagon",      g_VertexArt_POC_TrianglesExpandIntoHexagon_Source,      VERTEXART_TOPOLOGY_TRIANGLE, 18,   0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesRotateIntoSquare",       g_VertexArt_POC_TrianglesRotateIntoSquare_Source,       VERTEXART_TOPOLOGY_TRIANGLE, 12,   0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesRotateIntoPentagon",     g_VertexArt_POC_TrianglesRotateIntoPentagon_Source,     VERTEXART_TOPOLOGY_TRIANGLE, 15,   0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesRotateIntoStar",         g_VertexArt_POC_TrianglesRotateIntoStar_Source,         VERTEXART_TOPOLOGY_TRIANGLE, 30,   0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesSpinStarburst",          g_VertexArt_POC_TrianglesSpinStarburst_Source,          VERTEXART_TOPOLOGY_TRIANGLE, 36,   0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesFormRotatingOctagon",    g_VertexArt_POC_TrianglesFormRotatingOctagon_Source,    VERTEXART_TOPOLOGY_TRIANGLE, 24,   0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesFormRotatingDecagon",    g_VertexArt_POC_TrianglesFormRotatingDecagon_Source,    VERTEXART_TOPOLOGY_TRIANGLE, 30,   0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesCollapseToCenter",       g_VertexArt_POC_TrianglesCollapseToCenter_Source,       VERTEXART_TOPOLOGY_TRIANGLE, 36,   0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesExpandFromCenter",       g_VertexArt_POC_TrianglesExpandFromCenter_Source,       VERTEXART_TOPOLOGY_TRIANGLE, 48,   0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesOrbitAndRotatePolygon",  g_VertexArt_POC_TrianglesOrbitAndRotatePolygon_Source,  VERTEXART_TOPOLOGY_TRIANGLE, 24,   0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesMorphPolygonSides",      g_VertexArt_POC_TrianglesMorphPolygonSides_Source,      VERTEXART_TOPOLOGY_TRIANGLE, 24,   0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesSpiralPolygon",          g_VertexArt_POC_TrianglesSpiralPolygon_Source,          VERTEXART_TOPOLOGY_TRIANGLE, 3000, 0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesRotateScaleIndependently",g_VertexArt_POC_TrianglesRotateScaleIndependently_Source,VERTEXART_TOPOLOGY_TRIANGLE, 192, 0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesBuildGrowingFlower",     g_VertexArt_POC_TrianglesBuildGrowingFlower_Source,     VERTEXART_TOPOLOGY_TRIANGLE, 36,   0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesFlowerPetalsRotate",     g_VertexArt_POC_TrianglesFlowerPetalsRotate_Source,     VERTEXART_TOPOLOGY_TRIANGLE, 48,   0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesBuildRotatingGear",      g_VertexArt_POC_TrianglesBuildRotatingGear_Source,      VERTEXART_TOPOLOGY_TRIANGLE, 48,   0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesExplodeIntoCircle",      g_VertexArt_POC_TrianglesExplodeIntoCircle_Source,      VERTEXART_TOPOLOGY_TRIANGLE, 3000, 0, 0, 0, 0, 0, 0 },
    { L"POC_TrianglesCollapseFromPolygon",    g_VertexArt_POC_TrianglesCollapseFromPolygon_Source,    VERTEXART_TOPOLOGY_TRIANGLE, 30,   0, 0, 0, 0, 0, 0 },

    { L"POC_TriangulatedTriangleToSquare",
      g_VertexArt_POC_TriangulatedTriangleToSquare_Source,
      VERTEXART_TOPOLOGY_TRIANGLE,
      36,
      0, 0, 0, 0, 0, 0 },

    { L"POC_TriangulatedSquareToOctagon",
      g_VertexArt_POC_TriangulatedSquareToOctagon_Source,
      VERTEXART_TOPOLOGY_TRIANGLE,
      24,
      0, 0, 0, 0, 0, 0 },

    { L"POC_TriangulatedPentagonToStar",
      g_VertexArt_POC_TriangulatedPentagonToStar_Source,
      VERTEXART_TOPOLOGY_TRIANGLE,
      30,
      0, 0, 0, 0, 0, 0 },

    { L"POC_TriangulatedCircleToFlower",
      g_VertexArt_POC_TriangulatedCircleToFlower_Source,
      VERTEXART_TOPOLOGY_TRIANGLE,
      36,
      0, 0, 0, 0, 0, 0 },

    { L"POC_TriangulatedHexagonToGear",
      g_VertexArt_POC_TriangulatedHexagonToGear_Source,
      VERTEXART_TOPOLOGY_TRIANGLE,
      36,
      0, 0, 0, 0, 0, 0 },

    { L"POC_TriangulatedCircleToStar",
      g_VertexArt_POC_TriangulatedCircleToStar_Source,
      VERTEXART_TOPOLOGY_TRIANGLE,
      36,
      0, 0, 0, 0, 0, 0 },

    { L"POC_TriangulatedCircleToFlower1",
      g_VertexArt_POC_TriangulatedCircleToFlower_Source1,
      VERTEXART_TOPOLOGY_TRIANGLE,
      36,
      0, 0, 0, 0, 0, 0 },

    { L"POC_TriangulatedTriangleToStar",
      g_VertexArt_POC_TriangulatedTriangleToStar_Source,
      VERTEXART_TOPOLOGY_TRIANGLE,
      36,
      0, 0, 0, 0, 0, 0 },


    { L"POC_TopologyTriangle", g_VertexArt_POC_TopologyTriangle_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_TopologyTriangleFan", g_VertexArt_POC_TopologyTriangleFan_Source, VERTEXART_TOPOLOGY_TRI_FAN, 8, 0, 0, 0, 0, 0, 0 },
    { L"POC_TopologyTriangleStrip", g_VertexArt_POC_TopologyTriangleStrip_Source, VERTEXART_TOPOLOGY_TRI_STRIP, 4, 0, 0, 0, 0, 0, 0 },
    { L"POC_TopologyLine", g_VertexArt_POC_TopologyLine_Source, VERTEXART_TOPOLOGY_LINE, 4, 0, 0, 0, 0, 0, 0 },
    { L"POC_TopologyLineStrip", g_VertexArt_POC_TopologyLineStrip_Source, VERTEXART_TOPOLOGY_LINE_STRIP, 5, 0, 0, 0, 0, 0, 0 },
    { L"POC_TopologyLineLoop", g_VertexArt_POC_TopologyLineLoop_Source, VERTEXART_TOPOLOGY_LINE_LOOP, 4, 0, 0, 0, 0, 0, 0 },
    { L"POC_TopologyPoints", g_VertexArt_POC_TopologyPoints_Source, VERTEXART_TOPOLOGY_POINTS, 8, 0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleFanHexagon", g_VertexArt_POC_TriangleFanHexagon_Source, VERTEXART_TOPOLOGY_TRI_FAN, 8, 0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleFanOctagon", g_VertexArt_POC_TriangleFanOctagon_Source, VERTEXART_TOPOLOGY_TRI_FAN, 10, 0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleStripWave", g_VertexArt_POC_TriangleStripWave_Source, VERTEXART_TOPOLOGY_TRI_STRIP, 12, 0, 0, 0, 0, 0, 0 },
    { L"POC_TriangulatedHexagon", g_VertexArt_POC_TriangulatedHexagon_Source, VERTEXART_TOPOLOGY_TRIANGLE, 18, 0, 0, 0, 0, 0, 0 },
    { L"POC_TriangulatedOctagon", g_VertexArt_POC_TriangulatedOctagon_Source, VERTEXART_TOPOLOGY_TRIANGLE, 24, 0, 0, 0, 0, 0, 0 },
    { L"POC_RotateTriangleAroundCenter", g_VertexArt_POC_RotateTriangleAroundCenter_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_RotateSquareAroundCenter", g_VertexArt_POC_RotateSquareAroundCenter_Source, VERTEXART_TOPOLOGY_TRIANGLE, 6, 0, 0, 0, 0, 0, 0 },
    { L"POC_RotateAroundMovingPivot", g_VertexArt_POC_RotateAroundMovingPivot_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_NonUniformScale", g_VertexArt_POC_NonUniformScale_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_ScaleFromCenter", g_VertexArt_POC_ScaleFromCenter_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_ScaleFromMovingPivot", g_VertexArt_POC_ScaleFromMovingPivot_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_MoveHorizontal", g_VertexArt_POC_MoveHorizontal_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_MoveVertical", g_VertexArt_POC_MoveVertical_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_MoveInCircle", g_VertexArt_POC_MoveInCircle_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_MoveAlongSineWave", g_VertexArt_POC_MoveAlongSineWave_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_RotateAndScale", g_VertexArt_POC_RotateAndScale_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_RadialVertexWave", g_VertexArt_POC_RadialVertexWave_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_SineWaveAcrossVertices", g_VertexArt_POC_SineWaveAcrossVertices_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_RadialPulsePerVertex", g_VertexArt_POC_RadialPulsePerVertex_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_AlternatingVertexExpansion", g_VertexArt_POC_AlternatingVertexExpansion_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_OuterVerticesOscillate", g_VertexArt_POC_OuterVerticesOscillate_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_EveryOtherVertexMoves", g_VertexArt_POC_EveryOtherVertexMoves_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_TwoRingPolygon", g_VertexArt_POC_TwoRingPolygon_Source, VERTEXART_TOPOLOGY_TRIANGLE, 36, 0, 0, 0, 0, 0, 0 },
    { L"POC_TwoRingHexagon", g_VertexArt_POC_TwoRingHexagon_Source, VERTEXART_TOPOLOGY_TRIANGLE, 36, 0, 0, 0, 0, 0, 0 },
    { L"POC_ConcentricTriangles", g_VertexArt_POC_ConcentricTriangles_Source, VERTEXART_TOPOLOGY_TRIANGLE, 36, 0, 0, 0, 0, 0, 0 },
    { L"POC_RingExpansion", g_VertexArt_POC_RingExpansion_Source, VERTEXART_TOPOLOGY_TRIANGLE, 36, 0, 0, 0, 0, 0, 0 },
    { L"POC_RingCollapse", g_VertexArt_POC_RingCollapse_Source, VERTEXART_TOPOLOGY_TRIANGLE, 36, 0, 0, 0, 0, 0, 0 },
    { L"POC_RingMorph", g_VertexArt_POC_RingMorph_Source, VERTEXART_TOPOLOGY_TRIANGLE, 36, 0, 0, 0, 0, 0, 0 },
    { L"POC_RingTwist", g_VertexArt_POC_RingTwist_Source, VERTEXART_TOPOLOGY_TRIANGLE, 36, 0, 0, 0, 0, 0, 0 },
    { L"POC_RingWave", g_VertexArt_POC_RingWave_Source, VERTEXART_TOPOLOGY_TRIANGLE, 36, 0, 0, 0, 0, 0, 0 },
    { L"POC_SameVertexCountMorph", g_VertexArt_POC_SameVertexCountMorph_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_PerimeterVertexCorrespondence", g_VertexArt_POC_PerimeterVertexCorrespondence_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_OuterRingMorph", g_VertexArt_POC_OuterRingMorph_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleToHexagonMorph", g_VertexArt_POC_TriangleToHexagonMorph_Source, VERTEXART_TOPOLOGY_TRIANGLE, 18, 0, 0, 0, 0, 0, 0 },
    { L"POC_SquareToStarMorph", g_VertexArt_POC_SquareToStarMorph_Source, VERTEXART_TOPOLOGY_TRIANGLE, 24, 0, 0, 0, 0, 0, 0 },
    { L"POC_HexagonToGearMorph", g_VertexArt_POC_HexagonToGearMorph_Source, VERTEXART_TOPOLOGY_TRIANGLE, 36, 0, 0, 0, 0, 0, 0 },
    { L"POC_SafeTriangleMorph", g_VertexArt_POC_SafeTriangleMorph_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_SafePolygonMorph", g_VertexArt_POC_SafePolygonMorph_Source, VERTEXART_TOPOLOGY_TRIANGLE, 24, 0, 0, 0, 0, 0, 0 },
    { L"POC_LinearTimeRotation", g_VertexArt_POC_LinearTimeRotation_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_SinePulse", g_VertexArt_POC_SinePulse_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_SmoothPulse", g_VertexArt_POC_SmoothPulse_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_TriangleWaveMotion", g_VertexArt_POC_TriangleWaveMotion_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_SawtoothMotion", g_VertexArt_POC_SawtoothMotion_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_PingPongScale", g_VertexArt_POC_PingPongScale_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_PeriodicMorph", g_VertexArt_POC_PeriodicMorph_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_PhaseOffsetVertices", g_VertexArt_POC_PhaseOffsetVertices_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_AudioScale", g_VertexArt_POC_AudioScale_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_AudioLevelPulse", g_VertexArt_POC_AudioLevelPulse_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_AudioRadialExpansion", g_VertexArt_POC_AudioRadialExpansion_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_AudioVertexWave", g_VertexArt_POC_AudioVertexWave_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_AudioRotation", g_VertexArt_POC_AudioRotation_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },
    { L"POC_AudioShapeMorph", g_VertexArt_POC_AudioShapeMorph_Source, VERTEXART_TOPOLOGY_TRIANGLE, 3, 0, 0, 0, 0, 0, 0 },

};


static const UINT NUMBER_VERTEXART_SHADERS = sizeof(g_VertexArtShaders) / sizeof(g_VertexArtShaders[0]);

#endif