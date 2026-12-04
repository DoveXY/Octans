#ifndef OCTANS_UI_FONTS_H
#define OCTANS_UI_FONTS_H

#include "ui_internal.h"

namespace octans_ui {

bool CreateOctansTextFormat(
    IDWriteFactory *dwrite,
    DWRITE_FONT_WEIGHT weight,
    float font_size,
    DWRITE_TEXT_ALIGNMENT text_align,
    DWRITE_FONT_STRETCH stretch,
    bool add_ellipsis,
    ComPtr<IDWriteTextFormat> &out
);

const wchar_t *SystemEditFont(const wchar_t *text);

} /* namespace octans_ui */

#endif
