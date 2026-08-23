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


/* CRYB 4 KMACHINEWIP: faithful SM5 conversion of the supplied VertexShaderArt GLSL. */
static const char* g_VertexArt_Cryb4Kmachinewip_Source = R"(
#define VA_PI 3.14159265358979323846f
#define VA_MY 0.5f
#define VA_KP0 (-0.12f)
#define VA_KP1 0.5f
#define VA_KP2 0.72f
#define VA_KP3 2.0f

float3 va_hsv2rgb(float3 c)
{
	c = float3(c.x, clamp(c.yz, 0.0f, 1.0f));
	float4 K = float4(1.0f, 2.0f / 3.0f, 1.0f / 3.0f, 1.0f + VA_KP3);
	float3 p = abs(frac(c.xxx + K.xyz) * 6.0f - K.www);
	return c.z * lerp(K.xxx, clamp(p - K.xxx, 0.0f, 1.0f), c.y);
}

float4x4 va_rotX(float angle)
{
	float s = sin(angle);
	float c = cos(angle);
	return float4x4(
		1, 0,  0, 0,
		0, c, -s, 0,
		0, s,  c, 0,
		0, 0,  0, 1
	);
}

float4x4 va_rotZ(float angle)
{
	float s = sin(angle);
	float c = cos(angle);
	return float4x4(
		c, -s, 0, 0,
		s,  c, 0, 0,
		0,  0, 1, 0,
		0,  0, 0, 1
	);
}

float4x4 va_trans(float3 t)
{
	return float4x4(
		1, 0, 0, t.x,
		0, 1, 0, t.y,
		0, 0, 1, t.z,
		0, 0, 0, 1
	);
}

float4x4 va_scale(float3 s)
{
	return float4x4(
		s.x, 0,   0,   0,
		0,   s.y, 0,   0,
		0,   0,   s.z, 0,
		0,   0,   0,   1
	);
}

float4x4 va_lookAt(float3 eye, float3 target, float3 up)
{
	float3 zAxis = eye - target;
	float lenZ = length(zAxis);
	zAxis = (lenZ > 1e-5f) ? (zAxis / lenZ) : float3(0.0f, 0.0f, 1.0f);

	float3 xAxis = cross(up, zAxis);
	float lenX = length(xAxis);
	xAxis = (lenX > 1e-5f) ? (xAxis / lenX) : float3(1.0f, 0.0f, 0.0f);

	float3 yAxis = cross(zAxis, xAxis);

	return float4x4(
		xAxis.x, yAxis.x, zAxis.x, eye.x,
		xAxis.y, yAxis.y, zAxis.y, eye.y,
		xAxis.z, yAxis.z, zAxis.z, eye.z,
		0.0f,	0.0f,	0.0f,	1.0f
	);
}

float4x4 va_cameraLookAt(float3 eye, float3 target, float3 up)
{
	float3 zAxis = eye - target;
	float lenZ = length(zAxis);
	zAxis = (lenZ > 1e-5f) ? (zAxis / lenZ) : float3(0.0f, 0.0f, 1.0f);

	float3 xAxis = cross(up, zAxis);
	float lenX = length(xAxis);
	xAxis = (lenX > 1e-5f) ? (xAxis / lenX) : float3(1.0f, 0.0f, 0.0f);

	float3 yAxis = cross(zAxis, xAxis);

	return float4x4(
		xAxis.x,		  xAxis.y,		  xAxis.z,		  -dot(xAxis, eye),
		yAxis.x,		  yAxis.y,		  yAxis.z,		  -dot(yAxis, eye),
		zAxis.x,		  zAxis.y,		  zAxis.z,		  -dot(zAxis, eye),
		0.0f,			 0.0f,			 0.0f,			 1.0f
	);
}

float4x4 va_persp(float fov, float aspect, float zNear, float zFar)
{
	float f = 1.0f / tan(fov * 0.5f);
	float rangeInv = 1.0f / (zNear - zFar);

	return float4x4(
		f / aspect, 0, 0,						   0,
		0,		  f, 0,						   0,
		0,		  0, (zNear + zFar) * rangeInv,   2.0f * zNear * zFar * rangeInv,
		0,		  0, -1,						  0
	);
}

float3 va_fibonacciSphere(float samples, float i)
{
	float rnd = 1.0f;
	float offset = 2.0f / max(samples, 1.0f);
	float increment = VA_PI * (3.0f - sqrt(5.0f));

	float y = ((i * offset) - 1.0f) + (offset * 0.5f);
	float r = sqrt(max(0.0f, 1.0f - y * y));
	float phi = fmod(i + rnd, max(samples, 1.0f)) * increment;

	return float3(cos(phi) * r, y, sin(phi) * r);
}

void va_getCubePoint(uint id, out float3 position, out float3 normal)
{
	uint quadId = (id % 36u) / 6u;
	uint sideId = quadId % 3u;
	float flip = (quadId >= 3u) ? -1.0f : 1.0f;

	uint facePointId = id % 6u;
	uint pid = (facePointId - (facePointId / 3u)) % 6u;

	float a = (float)pid * (VA_PI * 0.5f) + (VA_PI * 0.25f);
	float3 p = float3(cos(a), 0.707106781f, sin(a)) * flip;
	float3 n = float3(0.0f, 1.0f, 0.0f) * flip;

	float lr = (float)(sideId % 2u);
	float ud = (sideId >= 2u) ? 1.0f : 0.0f;

	float4x4 mX = va_rotX(lr * VA_PI * 0.5f);
	float4x4 mZ = va_rotZ(ud * VA_PI * 0.5f);

	position = mul(mX, mul(mZ, float4(p, 1.0f))).xyz;
	normal = mul(mX, mul(mZ, float4(n, 0.0f))).xyz;
}

float va_getAudioS(float su, float t)
{
	float s1 = sound.SampleLevel(soundSampler, float2(lerp(0.2f, 0.0f, su), 0.00f), 0.0f).a;
	float s2 = sound.SampleLevel(soundSampler, float2(lerp(0.2f, 0.0f, su), 0.05f), 0.0f).a;
	float s3 = sound.SampleLevel(soundSampler, float2(lerp(1.2f, 0.0f, su), 0.10f), 0.0f).a;
	float s4 = sound.SampleLevel(soundSampler, float2(lerp(0.2f, 1.0f, su), 0.15f), 0.0f).a;

	float sum = s1 + s2 + s3 + s4;
	if (sum <= 0.001f)
	{
		// Procedural audio waveform fallback when live sound is inactive
		sum = 1.0f + 0.4f * sin(t * 1.5f + su * 6.28318f);
	}

	return lerp(0.0f, 0.25f, sum);
}

float4 GetPosition(uint logicalIndex, float vertexCount, float t)
{
	uint pointId = logicalIndex;
	float totalVerts = 100000.0f * VA_KP2;

	float3 pos, normal;
	va_getCubePoint(pointId, pos, normal);

	float cubeId = floor((float)pointId / 36.0f);
	float maxCubes = floor(totalVerts / 36.0f / VA_MY);

	float numCubes = maxCubes * lerp(0.1f, 1.0f, sin(t * 0.05f + VA_KP1) * 0.5f + 0.5f);
	float3 loc = va_fibonacciSphere(max(numCubes, 1.0f), cubeId);

	float cv = cubeId / max(numCubes, 1.0f);
	float s = va_getAudioS(cv, t);

	if (s < 0.2f)
	{
		return float4(0.0f, 0.0f, -2.0f, 1.0f);
	}

	float tm = t * 0.1f;
	float r = 50.0f;
	float3 eye = float3(cos(tm) * r, r, sin(tm) * r);
	float3 target = float3(0.0f, 0.0f, 0.0f);
	float3 up = float3(0.0f, 1.0f, 0.0f);

	float aspect = FX_Width / max(FX_Height, 1.0f);
	float fovRad = 100.0f * (VA_PI / 180.0f);

	float sc = lerp(1.8f, 20.0f, pow(clamp(1.0f - numCubes / maxCubes, 0.0f, 1.0f), 10.0f));
	float zScale = lerp(0.5f, s * 3.61f, pow(max(s, 1e-4f), 0.0030f));

	float4x4 P = va_persp(fovRad, aspect, 1.0f, 200.0f);
	float4x4 C = va_cameraLookAt(eye, target, up);
	float4x4 L = va_lookAt(loc * 45.0f, target, up);
	float4x4 S = va_scale(float3(sc, sc, zScale));
	float4x4 T = va_trans(float3(0.0f, 1.0f, 1.0f));
	float4x4 R = va_rotZ(s * VA_PI * 2.0f);

	float4x4 M = mul(P, mul(C, mul(L, mul(S, mul(T, R)))));
	float4 clipPos = mul(M, float4(pos, 1.0f));

	// Convert WebGL clip space Z [-w, +w] to DirectX 11 clip space Z [0, +w]
	clipPos.z = 0.5f * (clipPos.z + clipPos.w);

	return clipPos;
}

float4 GetColor(uint logicalIndex, float vertexCount, float t)
{
	uint pointId = logicalIndex;
	float totalVerts = 100000.0f * VA_KP2;

	float3 pos, normal;
	va_getCubePoint(pointId, pos, normal);

	float cubeId = floor((float)pointId / 36.0f);
	float maxCubes = floor(totalVerts / 36.0f / VA_MY);
	float numCubes = maxCubes * lerp(0.1f, 1.0f, sin(t * 0.05f + VA_KP1) * 0.5f + 0.5f);
	float3 loc = va_fibonacciSphere(max(numCubes, 1.0f), cubeId);

	float cv = cubeId / max(numCubes, 1.0f);
	float s = va_getAudioS(cv, t);

	float tm = t * 0.1f;
	float r = 50.0f;
	float3 eye = float3(cos(tm) * r, r, sin(tm) * r);
	float3 target = float3(0.0f, 0.0f, 0.0f);
	float3 up = float3(0.0f, 1.0f, 0.0f);

	float4x4 C = va_cameraLookAt(eye, target, up);
	float4x4 L = va_lookAt(loc * 45.0f, target, up);
	float sc = lerp(1.8f, 20.0f, pow(clamp(1.0f - numCubes / maxCubes, 0.0f, 1.0f), 10.0f));
	float zScale = lerp(0.5f, s * 3.61f, pow(max(s, 1e-4f), 0.0030f));
	float4x4 S = va_scale(float3(sc, sc, zScale));
	float4x4 T = va_trans(float3(0.0f, 1.0f, 1.0f));
	float4x4 R = va_rotZ(s * VA_PI * 2.0f);

	float4x4 M_norm = mul(C, mul(L, mul(S, mul(T, R))));
	float3 nWorld = normalize(mul(M_norm, float4(normal, 0.0f)).xyz);

	float3 lightDir = normalize(float3(0.3f, 0.4f, -1.0f));
	float lt = dot(nWorld, lightDir) * 0.5f + 0.5f;

	float hue = 0.4f + s * VA_KP0;
	float sat = 0.2f + s;
	float val = 1.0f;
	float3 color = va_hsv2rgb(float3(hue, sat, val));

	float4 col = float4(color * lt, s);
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
	{ L"CRYB 4 KMACHINE",		g_VertexArt_Cryb4Kmachinewip_Source,	VERTEXART_TOPOLOGY_TRIANGLE,	100000,	0,		0,		0,		6,		240,	20	},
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

};


static const UINT NUMBER_VERTEXART_SHADERS = sizeof(g_VertexArtShaders) / sizeof(g_VertexArtShaders[0]);

#endif