// nrender - native Neon, step 1: plays nd3d's recorded frames on the PC's GPU (SDL's GPU API: D3D12, or vkd3d
// under Proton), on the device of SDL's "gpu" renderer. Neon's render targets (its 512 x 512 layers and the
// 1280 x 720 backbuffer) are drawn `scale` times larger; textures it uploads keep their size.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>
#include <unordered_map>

#include "nd3d.h"

namespace nrender {

class Renderer {
 public:
  bool Create(SDL_GPUDevice* dev);
  void Destroy();
  // The render resolution: Neon's targets x scale (1-4). Applies to targets made from then on and the backbuffer.
  void SetScale(int scale);
  int Scale() const { return scale_; }
  // --neon_fill_screen: Neon's final composite (the one draw onto the backbuffer that isn't a clear) scaled until
  // it fills the screen (the console kept a TV-safe border).
  void SetFillScreen(bool on) { fill_screen_ = on; }
  // Plays one frame's commands, submitted on its own command buffer.
  void Play(const nd3d::Frame& f);
  // Neon's backbuffer (RGBA8), what the window shows.
  SDL_GPUTexture* Backbuffer() const;
  int BackbufferWidth() const { return nd3d::kBackbufferWidth * scale_; }
  int BackbufferHeight() const { return nd3d::kBackbufferHeight * scale_; }
  // Tests: an object's picture (render target or texture) saved as a BMP (waits for the GPU).
  bool Save(uint32_t id, const char* path);
  // Tests: while set, every resolve of the frames played is saved there as resolve_<n>_<id>.bmp.
  void DumpResolves(const std::string& dir) { dump_dir_ = dir; }

 private:
  std::string dump_dir_;
  int dump_seq_ = 0;
  struct Object {
    SDL_GPUTexture* tex = nullptr;
    uint32_t w = 0, h = 0;          // the GPU texture's size
    uint32_t neon_w = 0, neon_h = 0;  // the size Neon made it
    bool target = false;
  };
  Object* Get(uint32_t id);
  bool Make(Object& o, uint32_t w, uint32_t h);
  SDL_GPUGraphicsPipeline* Pipeline(const nd3d::DrawState& s);
  SDL_GPUSampler* Sampler(const nd3d::Sampler& s);

  SDL_GPUDevice* dev_ = nullptr;
  SDL_GPUShader* vs_ = nullptr;
  SDL_GPUShader* ps_ = nullptr;
  SDL_GPUTexture* black_ = nullptr;
  SDL_GPUBuffer* vbuf_ = nullptr;
  uint32_t vbuf_size_ = 0;
  SDL_GPUTransferBuffer* xfer_ = nullptr;
  uint32_t xfer_size_ = 0;
  std::unordered_map<uint32_t, Object> objects_;
  std::unordered_map<uint32_t, SDL_GPUGraphicsPipeline*> pipelines_;
  std::unordered_map<uint32_t, SDL_GPUSampler*> samplers_;
  int scale_ = 1;
  bool fill_screen_ = true;
};

}  // namespace nrender
