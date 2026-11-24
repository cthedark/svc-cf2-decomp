# stb_image

`stb_image.h` v2.34, the single-file image loader by Sean Barrett and contributors
(<https://github.com/nothings/stb>, file `stb_image.h` at commit
`6b5799bae8a1fe3792691ef4b72ae26434c3e799`, SHA-256
`dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020`). Unmodified.

Licence: public domain (Unlicense) or MIT, whichever you prefer; the text is in `LICENSE`
(copied from the end of the header). The project uses it under the MIT alternative.

Used only by `src/hires/png.cpp` to decode PNG art of hi-res packs (docs/upscale.md,
"Pack format cf2-gfx/2"), compiled with `STBI_ONLY_PNG` and `STBI_NO_STDIO`. Packs are the
user's own local files; stb_image's header notes it is not hardened against hostile
images, so do not load packs from untrusted sources.
