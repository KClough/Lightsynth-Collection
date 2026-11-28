// The one translation unit holding the miniaudio implementation (third_party/miniaudio, 0.11.21), with Ogg Vorbis
// decoding through its bundled stb_vorbis.

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
