// Native Neon (neon\src\nrender.cpp): the one vertex shader Neon draws with, as it computes. Vertex constants c0-c3 =
// projection x position matrix (rows), c4-c5 / c6-c7 = the two texture matrices (rows); a texture coordinate is
// (s, t, 0, 1). Colour 0xAARRGGBB -> (r, g, b, a). Neon's pixel shaders read texture coordinates 0 and 1 and the
// colour (the 360's D3D linked them to two or three interpolators per pixel shader; here always all three).
cbuffer Vs : register(b0, space1) {
  float4 c[8];
};

struct In {
  float3 pos : TEXCOORD0;
  uint argb : TEXCOORD1;
  float2 tc0 : TEXCOORD2;
  float2 tc1 : TEXCOORD3;
};

struct Out {
  float4 tc0 : TEXCOORD0;
  float4 tc1 : TEXCOORD1;
  float4 col : TEXCOORD2;
  float4 pos : SV_Position;
};

Out main(In v) {
  Out o;
  const float4 p = float4(v.pos, 1);
  o.pos = float4(dot(p, c[0]), dot(p, c[1]), dot(p, c[2]), dot(p, c[3]));
  const float4 t0 = float4(v.tc0, 0, 1), t1 = float4(v.tc1, 0, 1);
  o.tc0 = float4(dot(t0, c[4]), dot(t0, c[5]), 0, 1);
  o.tc1 = float4(dot(t1, c[6]), dot(t1, c[7]), 0, 1);
  o.col = float4((v.argb >> 16) & 255, (v.argb >> 8) & 255, v.argb & 255, v.argb >> 24) / 255.0;
  return o;
}
