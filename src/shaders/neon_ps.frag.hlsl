// Native Neon (neon\src\nrender.cpp): Neon's pixel shaders, chosen by number (its table of 27), each written from
// what it computes. Inputs: texture coordinates 0 / 1 and the vertex colour (col: z scales the effect, w fades it);
// textures on stages 0-2; constants c0-c4 as Neon sets them (offsets, weights, and the clamps c3 / c4).
cbuffer Ps : register(b0, space3) {
  float4 c[5];
  int shader;
  int3 pad_;
};
Texture2D tex0 : register(t0, space2);
Texture2D tex1 : register(t1, space2);
Texture2D tex2 : register(t2, space2);
SamplerState smp0 : register(s0, space2);
SamplerState smp1 : register(s1, space2);
SamplerState smp2 : register(s2, space2);

struct In {
  float4 tc0 : TEXCOORD0;
  float4 tc1 : TEXCOORD1;
  float4 col : TEXCOORD2;
};

float4 T0(float2 uv) { return tex0.Sample(smp0, uv); }
float4 T1(float2 uv) { return tex1.Sample(smp1, uv); }
float4 T2(float2 uv) { return tex2.Sample(smp2, uv); }
// The 360's conditional select, per component: a >= 0 ? b : c
float4 Ge(float4 a, float4 b, float4 c) { return float4(a.x >= 0 ? b.x : c.x, a.y >= 0 ? b.y : c.y,
                                                        a.z >= 0 ? b.z : c.z, a.w >= 0 ? b.w : c.w); }
// at most the limit (as Ge(x - lim, lim, x))
float4 Cap(float4 x, float4 lim) { return Ge(x - lim, lim, x); }
// The common ending: capped by c4, faded by the colour's alpha, capped by c3.
float4 Tail(float4 x, float4 col) { return Cap(Cap(x, c[4]) * col.w, c[3]); }
// A channel swap (12-17): toward s by the second texture's sum times col.z, capped by c3, faded.
float4 Swap(float4 b, float4 s, float4 a, float4 col) {
  const float k = dot(a, 1) * col.z;
  return Cap(b + k * (s - b), c[3]) * col.w;
}

float4 main(In i) : SV_Target {
  const float2 uv0 = i.tc0.xy, uv1 = i.tc1.xy;
  const float4 col = i.col;
  switch (shader) {
    case 0: {  // a mask: the texture's green x alpha, times the colour
      return col * (T0(uv0).y * col.w);
    }
    case 1: case 20: {  // texture, faded, capped
      return Cap(T0(uv0) * col.w, c[3]);
    }
    case 2: {  // blend toward texture 1 by col.z
      const float4 a = T1(uv1), b = T0(uv0);
      return Tail(b + (a - b) * col.z, col);
    }
    case 3: {  // blend toward texture 1 by its blue + alpha x col.z
      const float4 b = T0(uv0), a = T1(uv1);
      return Tail(b + (a.z + a.w) * col.z * (a - b), col);
    }
    case 4: {  // texture 0 scaled by texture 1's blue + alpha x col.z (no c4 cap)
      const float4 b = T0(uv0), a = T1(uv1);
      return Cap(b * ((a.z + a.w) * col.z) * col.w, c[3]);
    }
    case 5: {  // displaced by texture 1 (x col.z, x c1)
      const float2 d = T1(uv1).xy * col.z;
      return Cap(T0(d * c[1].xy + uv0) * col.w, c[3]);
    }
    case 6: {  // displaced by texture 1, then toward it by its green x c1.z
      const float4 a = T1(uv1);
      const float4 t = T0(uv0 + a.xy * col.z);
      return Cap((t + a.y * c[1].z * (a - t)) * col.w, c[3]);
    }
    case 7: {  // a radial push: offset from c0 scaled by texture 1, by its length
      const float2 r3 = uv0 + c[0].xy;
      const float2 q = T1(uv1).xy * r3;
      const float s = dot(q * q, 1);
      const float len = s > 0 ? sqrt(s) : 0;
      return Cap(T0(r3 * (len * col.z) + uv0) * col.w, c[3]);
    }
    case 8: {  // texture 0 sampled toward uv1 by texture 1's red, then toward texture 1 by col.z
      const float4 a = T1(uv1);
      const float4 t = T0(a.x * (uv0 - uv1) + uv1);
      return Cap(a + (t - a) * col.z, c[4]) * col.w;
    }
    case 9: {  // seven taps along texture 1 (x col.z) from uv0 + c0, weighted c1.w
      const float2 d = T1(uv1).xy * col.z;
      const float2 p = uv0 + c[0].xy;
      float4 sum = 0;
      [unroll] for (int k = 0; k < 7; ++k) sum += T0(p + d * k) * c[1].w;
      return Tail(sum, col);
    }
    case 10: {  // seven taps from uv0 + c0 toward c2 (x col.z), weights c1.w x c2.z^k, plus c0.w
      const float2 p = uv0 + c[0].xy;
      const float2 d = (c[2].xy - p) * col.z;
      float4 sum = T0(p) * c[1].w + c[0].w;
      float w = c[1].w * c[2].z;
      [unroll] for (int k = 1; k < 7; ++k) {
        sum += T0(p + d * k) * w;
        w *= c[2].z;
      }
      return Tail(sum, col);
    }
    case 11: {  // blend from texture 1 toward texture 0 by texture 1's blue + alpha x col.z
      const float4 b = T0(uv0), a = T1(uv1);
      return Tail(a + (a.z + a.w) * col.z * (b - a), col);
    }
    case 12: { const float4 a = T1(uv1), b = T0(uv0); return Swap(b, b.yxzw, a, col); }
    case 13: { const float4 a = T1(uv1), b = T0(uv0); return Swap(b, b.zyxw, a, col); }
    case 14: { const float4 a = T1(uv1), b = T0(uv0); return Swap(b, b.xzyw, a, col); }
    case 15: { const float4 a = T1(uv1), b = T0(uv0); return Swap(b, b.yzxw, a, col); }
    case 16: { const float4 a = T1(uv1), b = T0(uv0); return Swap(b, b.zxyw, a, col); }
    case 17: { const float4 a = T1(uv1), b = T0(uv0); return Swap(b, float4(1 - b.xyz, b.w), a, col); }
    case 18: {  // texture 0 scaled by texture 1's green x col.z, faded
      const float k = T1(uv1).y * col.z;
      return T0(uv0) * k * col.w;
    }
    case 19: {  // brightened by 2 col.z, wrapping past 1
      const float4 r = T0(uv0) * col.w * (2 * col.z);
      return Cap(Ge(r - 1, r - 1, Cap(r, c[4])), c[3]);
    }
    case 21: {  // texture 0 toward texture 1 (capped) by texture 2's blue x col.z
      const float4 t = T0(uv0);
      const float m = T2(uv0).z * col.z;
      const float4 a = Cap(T1(uv1), c[3]);
      return Cap(t + m * (a - t), c[3]) * col.w;
    }
    case 22: {  // texture 1 toward texture 0 x texture 2 by col.z
      const float4 a = T1(uv1);
      const float4 p = T0(uv0) * T2(uv0);
      return Cap(a + (p - a) * col.z, c[3]) * col.w;
    }
    case 23: {  // displaced by texture 1, toward texture 2 by its green x c1.z
      const float2 a = T1(uv1).xy;
      const float4 t = T0(uv0 + a * col.z), u = T2(uv0);
      return Cap(u + a.y * c[1].z * (t - u), c[3]) * col.w;
    }
    case 24: {  // displaced by textures 1 and 2 (x col.z)
      const float2 a = T1(uv1).xy * col.z, b = T2(uv0).xy * col.z;
      return Cap(T0(uv0 + a + b), c[3]) * col.w;
    }
    case 25: {  // displaced by textures 1 and 2, capped by c4, toward texture 1 by its green x c1.z
      const float4 a = T1(uv1);
      const float2 b = T2(uv0).xy * col.z;
      const float4 t = Cap(T0(uv0 + a.xy * col.z + b), c[4]);
      return Cap(t + a.y * c[1].z * (a - t), c[3]) * col.w;
    }
    default: {  // 26 (and 27): texture, faded
      return T0(uv0) * col.w;
    }
  }
}
