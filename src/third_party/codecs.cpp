// Single translation unit instantiating public-domain/MIT-0 single-header codecs:
// - stb_image (JPEG decode + RFC 1950/1951 zlib/raw-deflate inflate)
// - stb_image_write (PNG output for headless verification)
// - dr_mp3 (MPEG-2 Layer III Shockwave Audio decoding)

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#include "stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#define DR_MP3_IMPLEMENTATION
#define DR_MP3_NO_STDIO
#include "dr_mp3.h"
