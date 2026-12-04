#include "ui_brand.h"

namespace octans_ui {

struct RingSample {
    float ox, oy;
    float ix, iy;
};

/* Exact 65-sample tapered O-ring extracted from assets/octans-wordmark-light.svg
 * (center: 160.82, 114.69, outer radius ~84.80). */
static constexpr RingSample kWmRingSamples[65] = {
    {234.12f,73.46f,232.24f,74.48f}, {237.62f,80.01f,235.12f,81.06f}, {240.55f,86.86f,237.39f,87.84f},
    {242.68f,94.01f,239.22f,94.73f}, {244.18f,101.34f,240.43f,101.74f}, {245.01f,108.77f,240.99f,108.83f},
    {245.20f,116.27f,240.93f,115.93f}, {244.73f,123.76f,240.22f,122.97f}, {243.60f,131.20f,238.88f,129.92f},
    {241.81f,138.52f,236.93f,136.70f}, {239.37f,145.66f,234.40f,143.27f}, {236.30f,152.58f,231.29f,149.58f},
    {232.63f,159.21f,227.64f,155.57f}, {228.36f,165.49f,223.48f,161.20f}, {223.55f,171.38f,218.85f,166.44f},
    {218.21f,176.81f,213.80f,171.24f}, {212.40f,181.76f,208.34f,175.56f}, {206.15f,186.17f,202.55f,179.39f},
    {199.51f,190.00f,196.45f,182.69f}, {192.56f,193.21f,190.10f,185.46f}, {185.32f,195.79f,183.54f,187.64f},
    {177.87f,197.69f,176.82f,189.26f}, {170.28f,198.92f,170.00f,190.29f}, {162.61f,199.44f,163.12f,190.71f},
    {154.91f,199.26f,156.23f,190.56f}, {147.26f,198.38f,149.38f,189.81f}, {139.72f,196.80f,142.62f,188.47f},
    {132.36f,194.53f,136.00f,186.55f}, {125.24f,191.61f,129.57f,184.07f}, {118.41f,188.05f,123.38f,181.05f},
    {111.96f,183.88f,117.45f,177.49f}, {105.91f,179.16f,111.86f,173.43f}, {100.32f,173.90f,106.63f,168.90f},
    {95.24f,168.17f,101.81f,163.92f}, {90.70f,162.00f,97.43f,158.54f}, {86.75f,155.47f,93.53f,152.78f},
    {83.41f,148.62f,90.15f,146.69f}, {80.70f,141.50f,87.29f,140.32f}, {78.65f,134.19f,85.02f,133.71f},
    {77.25f,126.74f,83.34f,126.90f}, {76.53f,119.20f,82.25f,119.97f}, {76.49f,111.65f,81.80f,112.94f},
    {77.11f,104.13f,81.96f,105.90f}, {78.40f,96.71f,82.77f,98.88f}, {80.32f,89.45f,84.20f,91.94f},
    {82.88f,82.40f,86.24f,85.16f}, {86.04f,75.62f,88.90f,78.57f}, {89.78f,69.14f,92.14f,72.24f},
    {94.06f,63.02f,95.94f,66.22f}, {98.87f,57.32f,100.28f,60.55f}, {104.14f,52.06f,105.13f,55.31f},
    {109.84f,47.29f,110.42f,50.51f}, {115.94f,43.03f,116.14f,46.21f}, {122.39f,39.33f,122.22f,42.43f},
    {129.12f,36.22f,128.63f,39.22f}, {136.11f,33.71f,135.29f,36.60f}, {143.28f,31.81f,142.17f,34.59f},
    {150.60f,30.55f,149.21f,33.20f}, {157.99f,29.96f,156.34f,32.45f}, {165.41f,30.02f,163.51f,32.34f},
    {172.79f,30.72f,170.67f,32.87f}, {180.08f,32.09f,177.75f,34.03f}, {187.22f,34.11f,184.69f,35.82f},
    {194.09f,36.89f,191.50f,38.11f}, {200.67f,40.27f,198.10f,40.95f}
};

/* Exact 49-sample tray-optimized O-ring extracted from assets/octans-tray-white.svg
 * (24x24 viewBox, center: 12.0, 12.0). */
static constexpr RingSample kTrayRingSamples[49] = {
    {20.33f,8.80f,19.35f,9.18f}, {20.80f,9.72f,19.46f,10.06f}, {21.09f,10.72f,19.54f,10.93f},
    {21.21f,11.76f,19.58f,11.78f}, {21.22f,12.81f,19.52f,12.63f}, {21.09f,13.85f,19.37f,13.46f},
    {20.87f,14.88f,19.12f,14.27f}, {20.52f,15.88f,18.79f,15.04f}, {20.06f,16.84f,18.37f,15.76f},
    {19.50f,17.75f,17.87f,16.43f}, {18.82f,18.59f,17.31f,17.03f}, {18.05f,19.34f,16.69f,17.56f},
    {17.21f,20.02f,16.01f,18.03f}, {16.27f,20.58f,15.30f,18.41f}, {15.29f,21.04f,14.55f,18.72f},
    {14.25f,21.37f,13.77f,18.94f}, {13.18f,21.58f,12.98f,19.08f}, {12.08f,21.66f,12.17f,19.13f},
    {10.99f,21.62f,11.38f,19.10f}, {9.90f,21.44f,10.59f,18.98f}, {8.85f,21.14f,9.81f,18.78f},
    {7.84f,20.71f,9.05f,18.50f}, {6.89f,20.18f,8.34f,18.14f}, {6.01f,19.53f,7.65f,17.71f},
    {5.22f,18.78f,7.03f,17.20f}, {4.52f,17.95f,6.45f,16.63f}, {3.92f,17.05f,5.94f,16.00f},
    {3.44f,16.09f,5.50f,15.31f}, {3.06f,15.08f,5.14f,14.57f}, {2.81f,14.04f,4.85f,13.79f},
    {2.68f,12.98f,4.66f,12.99f}, {2.67f,11.92f,4.54f,12.15f}, {2.77f,10.87f,4.54f,11.32f},
    {3.00f,9.84f,4.63f,10.47f}, {3.33f,8.85f,4.81f,9.64f}, {3.78f,7.90f,5.09f,8.83f},
    {4.32f,7.01f,5.46f,8.07f}, {4.96f,6.19f,5.93f,7.34f}, {5.67f,5.44f,6.47f,6.67f},
    {6.46f,4.79f,7.09f,6.07f}, {7.32f,4.22f,7.78f,5.54f}, {8.24f,3.75f,8.53f,5.10f},
    {9.20f,3.38f,9.32f,4.75f}, {10.20f,3.13f,10.15f,4.49f}, {11.21f,2.98f,11.01f,4.32f},
    {12.23f,2.96f,11.88f,4.25f}, {13.26f,3.04f,12.74f,4.28f}, {14.25f,3.29f,13.61f,4.41f},
    {15.18f,3.72f,14.49f,4.52f}
};

static inline D2D1_MATRIX_3X2_F MultiplyMatrix(const D2D1_MATRIX_3X2_F &a, const D2D1_MATRIX_3X2_F &b) {
    D2D1_MATRIX_3X2_F r = {};
    r._11 = a._11 * b._11 + a._12 * b._21;
    r._12 = a._11 * b._12 + a._12 * b._22;
    r._21 = a._21 * b._11 + a._22 * b._21;
    r._22 = a._21 * b._12 + a._22 * b._22;
    r._31 = a._31 * b._11 + a._32 * b._21 + b._31;
    r._32 = a._31 * b._12 + a._32 * b._22 + b._32;
    return r;
}

static inline D2D1_MATRIX_3X2_F MatrixTransformRotateScale(
    float cx, float cy, float scale, float deg
) {
    float rad = deg * 0.017453292519943295f;
    float c = cosf(rad) * scale;
    float s = sinf(rad) * scale;
    D2D1_MATRIX_3X2_F m = {};
    m._11 = c;  m._12 = s;
    m._21 = -s; m._22 = c;
    m._31 = cx - cx * c + cy * s;
    m._32 = cy - cx * s - cy * c;
    return m;
}

static void CreateBrandLinearBrush(
    ID2D1RenderTarget *rt,
    float x1, float y1,
    float x2, float y2,
    const D2D1_GRADIENT_STOP *stops,
    UINT32 stop_count,
    float alpha,
    ComPtr<ID2D1LinearGradientBrush> &out
) {
    ComPtr<ID2D1GradientStopCollection> col;
    if (FAILED(rt->CreateGradientStopCollection(
            stops, stop_count, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, col.Put()))) {
        return;
    }
    D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES lg = { MakePt(x1, y1), MakePt(x2, y2) };
    D2D1_BRUSH_PROPERTIES bp = { ClampF(alpha, 0.0f, 1.0f), MatrixIdentity() };
    rt->CreateLinearGradientBrush(&lg, &bp, col.Get(), out.Put());
}

/* Build a closed tapered ring path revealed clockwise from index 0 up to `progress` [0..1]. */
static bool BuildTaperedRingGeometry(
    ID2D1Factory *factory,
    const RingSample *samples,
    size_t count,
    float progress,
    ComPtr<ID2D1PathGeometry> &out
) {
    float p = ClampF(progress, 0.0f, 1.0f);
    if (p < 0.01f || !factory || count < 3) return false;
    if (FAILED(factory->CreatePathGeometry(out.Put()))) return false;

    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(out->Open(sink.Put()))) return false;

    float f_end = p * static_cast<float>(count - 1);
    size_t idx = static_cast<size_t>(floorf(f_end));
    float frac = f_end - static_cast<float>(idx);
    if (idx >= count - 1) {
        idx = count - 1;
        frac = 0.0f;
    }

    D2D1_POINT_2F tip_out = (idx < count - 1)
        ? MakePt(LerpF(samples[idx].ox, samples[idx + 1].ox, frac),
                 LerpF(samples[idx].oy, samples[idx + 1].oy, frac))
        : MakePt(samples[idx].ox, samples[idx].oy);
    D2D1_POINT_2F tip_in = (idx < count - 1)
        ? MakePt(LerpF(samples[idx].ix, samples[idx + 1].ix, frac),
                 LerpF(samples[idx].iy, samples[idx + 1].iy, frac))
        : MakePt(samples[idx].ix, samples[idx].iy);

    sink->BeginFigure(MakePt(samples[0].ox, samples[0].oy), D2D1_FIGURE_BEGIN_FILLED);
    for (size_t i = 1; i <= idx; ++i) {
        sink->AddLine(MakePt(samples[i].ox, samples[i].oy));
    }
    if (frac > 0.01f) {
        sink->AddLine(tip_out);
    }

    /* Rounded leading endcap from outer tip to inner tip */
    float dx_tip = tip_out.x - tip_in.x;
    float dy_tip = tip_out.y - tip_in.y;
    float tip_r = sqrtf(dx_tip * dx_tip + dy_tip * dy_tip) * 0.5f;
    if (tip_r < 0.1f) tip_r = 0.1f;
    D2D1_ARC_SEGMENT cap_end = {
        tip_in,
        { tip_r, tip_r },
        0.0f,
        D2D1_SWEEP_DIRECTION_CLOCKWISE,
        D2D1_ARC_SIZE_SMALL
    };
    sink->AddArc(&cap_end);

    for (size_t k = idx + 1; k > 0; --k) {
        sink->AddLine(MakePt(samples[k - 1].ix, samples[k - 1].iy));
    }

    /* Rounded tail endcap from inner[0] back to outer[0] */
    float dx0 = samples[0].ox - samples[0].ix;
    float dy0 = samples[0].oy - samples[0].iy;
    float r0 = sqrtf(dx0 * dx0 + dy0 * dy0) * 0.5f;
    if (r0 < 0.1f) r0 = 0.1f;
    D2D1_ARC_SEGMENT cap_start = {
        MakePt(samples[0].ox, samples[0].oy),
        { r0, r0 },
        0.0f,
        D2D1_SWEEP_DIRECTION_CLOCKWISE,
        D2D1_ARC_SIZE_SMALL
    };
    sink->AddArc(&cap_start);

    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    return SUCCEEDED(sink->Close());
}

static bool BuildPolarStarGeometry(
    ID2D1Factory *factory,
    float sx, float sy,
    float rx, float ry,
    float kx, float ky,
    ComPtr<ID2D1PathGeometry> &out
) {
    if (!factory || FAILED(factory->CreatePathGeometry(out.Put()))) return false;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(out->Open(sink.Put()))) return false;

    sink->BeginFigure(MakePt(sx, sy - ry), D2D1_FIGURE_BEGIN_FILLED);
    D2D1_BEZIER_SEGMENT q1 = { MakePt(sx, sy - ky), MakePt(sx + kx, sy), MakePt(sx + rx, sy) };
    D2D1_BEZIER_SEGMENT q2 = { MakePt(sx + kx, sy), MakePt(sx, sy + ky), MakePt(sx, sy + ry) };
    D2D1_BEZIER_SEGMENT q3 = { MakePt(sx, sy + ky), MakePt(sx - kx, sy), MakePt(sx - rx, sy) };
    D2D1_BEZIER_SEGMENT q4 = { MakePt(sx - kx, sy), MakePt(sx, sy - ky), MakePt(sx, sy - ry) };
    sink->AddBezier(&q1);
    sink->AddBezier(&q2);
    sink->AddBezier(&q3);
    sink->AddBezier(&q4);
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    return SUCCEEDED(sink->Close());
}

static void RenderPolarStar(
    ID2D1Factory *factory,
    ID2D1RenderTarget *rt,
    float sx, float sy,
    float rx, float ry,
    float kx, float ky,
    D2D1_COLOR_F fill_col,
    D2D1_COLOR_F glow_col,
    bool has_glow,
    float progress,
    float alpha,
    const D2D1_MATRIX_3X2_F &base_xf
) {
    float p = ClampF(progress, 0.0f, 1.0f);
    if (p <= 0.01f) return;

    float star_a = alpha;
    float star_scale = 1.0f;
    float star_deg = 0.0f;
    if (p < 0.999f) {
        if (p < 0.60f) {
            float k = EaseOutCubic(p / 0.60f);
            star_a *= ClampF(p / 0.60f, 0.0f, 1.0f);
            star_scale = LerpF(0.15f, 1.12f, k);
            star_deg = LerpF(-35.0f, 3.0f, k);
        } else {
            float k = EaseOutCubic((p - 0.60f) / 0.40f);
            star_scale = LerpF(1.12f, 1.0f, k);
            star_deg = LerpF(3.0f, 0.0f, k);
        }
    }

    ComPtr<ID2D1PathGeometry> star_geom;
    if (!BuildPolarStarGeometry(factory, sx, sy, rx, ry, kx, ky, star_geom)) return;

    if (p < 0.999f) {
        D2D1_MATRIX_3X2_F anim_xf = MatrixTransformRotateScale(sx, sy, star_scale, star_deg);
        rt->SetTransform(MultiplyMatrix(anim_xf, base_xf));
    }

    if (has_glow) {
        ComPtr<ID2D1SolidColorBrush> gb;
        glow_col.a *= (star_a * 0.35f);
        rt->CreateSolidColorBrush(glow_col, gb.Put());
        if (gb) {
            ComPtr<ID2D1StrokeStyle> rjoin;
            D2D1_STROKE_STYLE_PROPERTIES sp = {};
            sp.lineJoin = D2D1_LINE_JOIN_ROUND;
            sp.miterLimit = 2.0f;
            factory->CreateStrokeStyle(sp, nullptr, 0, rjoin.Put());
            rt->DrawGeometry(star_geom.Get(), gb.Get(), ry * 0.08f, rjoin.Get());
        }
    }

    ComPtr<ID2D1SolidColorBrush> sb;
    fill_col.a *= star_a;
    rt->CreateSolidColorBrush(fill_col, sb.Put());
    if (sb) {
        rt->FillGeometry(star_geom.Get(), sb.Get());
    }

    if (p < 0.999f) {
        rt->SetTransform(base_xf);
    }
}

void DrawOctansLogo(
    ID2D1Factory *factory,
    ID2D1RenderTarget *rt,
    float cx,
    float cy,
    float radius,
    bool is_dark,
    bool compact_tray,
    float progress,
    float alpha
) {
    if (!factory || !rt || radius <= 1.0f || alpha <= 0.01f) return;

    float p = ClampF(progress, 0.0f, 1.0f);
    float eased = EaseOutCubic(p);

    D2D1_MATRIX_3X2_F prev_xf = {};
    rt->GetTransform(&prev_xf);

    if (compact_tray) {
        /* Exact 24x24 tray-optimized O-mark (pure transparent background) */
        constexpr float kTrayRefX = 12.0f;
        constexpr float kTrayRefY = 12.0f;
        constexpr float kTrayRefR = 9.85f;
        float scale = radius / kTrayRefR;

        D2D1_MATRIX_3X2_F svg_xf = {};
        svg_xf._11 = scale;
        svg_xf._22 = scale;
        svg_xf._31 = cx - kTrayRefX * scale;
        svg_xf._32 = cy - kTrayRefY * scale;
        D2D1_MATRIX_3X2_F combined_xf = MultiplyMatrix(svg_xf, prev_xf);
        rt->SetTransform(combined_xf);

        D2D1_COLOR_F ink = is_dark ? HexColor(0xFFFFFF, 0.98f * alpha) : HexColor(0x141416, 0.96f * alpha);

        ComPtr<ID2D1PathGeometry> ring_geom;
        if (BuildTaperedRingGeometry(factory, kTrayRingSamples, 49, eased, ring_geom)) {
            ComPtr<ID2D1SolidColorBrush> rb;
            rt->CreateSolidColorBrush(ink, rb.Put());
            if (rb) {
                rt->FillGeometry(ring_geom.Get(), rb.Get());
            }
        }

        RenderPolarStar(
            factory,
            rt,
            17.94f, 6.06f,
            3.50f, 4.10f,
            0.56f, 0.66f,
            ink,
            ink,
            false,
            p,
            alpha,
            combined_xf
        );
    } else {
        /* Full-fidelity O-mark + polar star (transparent background) */
        constexpr float kWmRefX = 160.82f;
        constexpr float kWmRefY = 114.69f;
        constexpr float kWmRefR = 85.20f;
        float scale = radius / kWmRefR;

        D2D1_MATRIX_3X2_F svg_xf = {};
        svg_xf._11 = scale;
        svg_xf._22 = scale;
        svg_xf._31 = cx - kWmRefX * scale;
        svg_xf._32 = cy - kWmRefY * scale;
        D2D1_MATRIX_3X2_F combined_xf = MultiplyMatrix(svg_xf, prev_xf);
        rt->SetTransform(combined_xf);

        ComPtr<ID2D1PathGeometry> ring_geom;
        if (BuildTaperedRingGeometry(factory, kWmRingSamples, 65, eased, ring_geom)) {
            if (is_dark) {
                ComPtr<ID2D1SolidColorBrush> glow_b;
                rt->CreateSolidColorBrush(MakeColor(1.0f, 1.0f, 1.0f, 0.08f * alpha * eased), glow_b.Put());
                if (glow_b) {
                    rt->DrawGeometry(ring_geom.Get(), glow_b.Get(), 1.8f / scale);
                }
            }

            static const D2D1_GRADIENT_STOP kDarkRingStops[4] = {
                { 0.00f, HexColor(0x7B889D, 1.0f) },
                { 0.48f, HexColor(0xCBD4E2, 1.0f) },
                { 0.82f, HexColor(0xF2F6FC, 1.0f) },
                { 1.00f, HexColor(0xFFFFFF, 1.0f) }
            };
            static const D2D1_GRADIENT_STOP kLightRingStops[4] = {
                { 0.00f, HexColor(0x94A3B8, 1.0f) },
                { 0.46f, HexColor(0x3B4963, 1.0f) },
                { 0.82f, HexColor(0x141E33, 1.0f) },
                { 1.00f, HexColor(0x090F1E, 1.0f) }
            };
            ComPtr<ID2D1LinearGradientBrush> ring_brush;
            CreateBrandLinearBrush(
                rt,
                218.5f, 51.6f, 144.7f, 191.0f,
                is_dark ? kDarkRingStops : kLightRingStops,
                4,
                alpha,
                ring_brush
            );
            if (ring_brush) {
                rt->FillGeometry(ring_geom.Get(), ring_brush.Get());
            }
        }

        RenderPolarStar(
            factory,
            rt,
            219.10f, 55.12f,
            22.00f, 26.50f,
            3.08f, 3.71f,
            is_dark ? HexColor(0x84F8FF, 1.0f) : HexColor(0x0EA5E9, 1.0f),
            HexColor(0x5CEEFF, 0.32f),
            is_dark,
            p,
            alpha,
            combined_xf
        );
    }

    rt->SetTransform(prev_xf);
}

} /* namespace octans_ui */
