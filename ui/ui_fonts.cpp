#include "ui_fonts.h"
#include <dwrite_2.h>

namespace octans_ui {

// DirectWrite exposes the Windows 11 variable family by optical size.
static const wchar_t *LatinFamily() {
    static const bool available = [] {
        ComPtr<IDWriteFactory> factory;
        ComPtr<IDWriteFontCollection> fonts;
        UINT32 index = 0;
        BOOL found = FALSE;
        return SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                          reinterpret_cast<IUnknown **>(factory.Put()))) &&
               SUCCEEDED(factory->GetSystemFontCollection(fonts.Put())) &&
               SUCCEEDED(fonts->FindFamilyName(L"Segoe UI Variable Text", &index, &found)) && found;
    }();
    return available ? L"Segoe UI Variable Text" : L"Segoe UI";
}

const wchar_t *SystemEditFont(const wchar_t *text) {
    for (; text && *text; ++text) {
        if (*text >= 0x2E80) return L"Microsoft YaHei UI";
    }
    return LatinFamily();
}

// Use installed families only. Keep Windows fallback for symbols and other scripts.
static void UseChineseFallback(IDWriteFactory *factory, IDWriteTextFormat *format) {
    ComPtr<IDWriteFactory2> dw;
    ComPtr<IDWriteTextFormat1> fmt;
    ComPtr<IDWriteFontFallbackBuilder> builder;
    ComPtr<IDWriteFontFallback> system, fallback;
    if (FAILED(factory->QueryInterface(__uuidof(IDWriteFactory2), dw.PutVoid())) ||
        FAILED(format->QueryInterface(__uuidof(IDWriteTextFormat1), fmt.PutVoid())) ||
        FAILED(dw->CreateFontFallbackBuilder(builder.Put())) ||
        FAILED(dw->GetSystemFontFallback(system.Put()))) return;

    const DWRITE_UNICODE_RANGE ranges[] = {
        {0x2E80, 0x303F}, {0x3400, 0x4DBF}, {0x4E00, 0x9FFF},
        {0xF900, 0xFAFF}, {0xFF00, 0xFFEF}
    };
    const wchar_t *families[] = {L"Microsoft YaHei UI"};
    if (SUCCEEDED(builder->AddMapping(ranges, ARRAYSIZE(ranges), families, 1, nullptr, nullptr, nullptr, 1.0f)) &&
        SUCCEEDED(builder->AddMappings(system.Get())) &&
        SUCCEEDED(builder->CreateFontFallback(fallback.Put()))) {
        fmt->SetFontFallback(fallback.Get());
    }
}

bool CreateOctansTextFormat(
    IDWriteFactory *dwrite,
    DWRITE_FONT_WEIGHT weight,
    float font_size,
    DWRITE_TEXT_ALIGNMENT text_align,
    DWRITE_FONT_STRETCH stretch,
    bool add_ellipsis,
    ComPtr<IDWriteTextFormat> &out
) {
    if (!dwrite) return false;
    if (FAILED(dwrite->CreateTextFormat(LatinFamily(), nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                        stretch, font_size, L"zh-CN", out.Put()))) return false;
    UseChineseFallback(dwrite, out.Get());
    out->SetTextAlignment(text_align);
    out->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    out->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);

    if (add_ellipsis) {
        DWRITE_TRIMMING trimming = {};
        trimming.granularity = DWRITE_TRIMMING_GRANULARITY_CHARACTER;
        ComPtr<IDWriteInlineObject> ellipsis;
        if (SUCCEEDED(dwrite->CreateEllipsisTrimmingSign(out.Get(), ellipsis.Put()))) {
            out->SetTrimming(&trimming, ellipsis.Get());
        }
    }
    return true;
}

} /* namespace octans_ui */
