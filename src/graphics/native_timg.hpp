#pragma once
struct ResTIMG;
namespace galaxy::compat {
// The resource that owns the pixels must stay live.
unsigned char* timg_image(const ResTIMG*);
unsigned char* timg_palette(const ResTIMG*);
void copy_timg_reference(ResTIMG&, const ResTIMG&);
}
