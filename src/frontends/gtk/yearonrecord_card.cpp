#include "yearonrecord.h"

#include "app.h"
#include "sandbox.h"
#include "socialshare.h"
#include "spacing.h"
#include "widgets.h"

#include <adwaita.h>
#include <langinfo.h>
#include <pango/pangocairo.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

namespace loom::gtk::yor {

// ============================================================================================
// colour
// ============================================================================================
namespace {

double lin(double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double lum(const Rgb &c) { return 0.2126 * lin(c.r) + 0.7152 * lin(c.g) + 0.0722 * lin(c.b); }
double contrast(const Rgb &a, const Rgb &b)
{
    const double x = lum(a), y = lum(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
Rgb mix(const Rgb &a, const Rgb &b, double t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }

Rgb hsl(double h, double s, double l)
{
    h = std::fmod(std::fmod(h, 360) + 360, 360);
    s = std::clamp(s, 0.0, 1.0);
    const double c = (1 - std::fabs(2 * l - 1)) * s, x = c * (1 - std::fabs(std::fmod(h / 60, 2) - 1)), m = l - c / 2;
    const double t[6][3] = {{c, x, 0}, {x, c, 0}, {0, c, x}, {0, x, c}, {x, 0, c}, {c, 0, x}};
    const int i = std::min(5, int(h / 60));
    return {t[i][0] + m, t[i][1] + m, t[i][2] + m};
}

void toHsl(const Rgb &c, double *h, double *s, double *l)
{
    const double mx = std::max({c.r, c.g, c.b}), mn = std::min({c.r, c.g, c.b}), d = mx - mn;
    *l = (mx + mn) / 2;
    *s = d < 1e-6 ? 0 : d / (1 - std::fabs(2 * *l - 1));
    *h = d < 1e-6 ? 0 : 60 * (mx == c.r ? std::fmod((c.g - c.b) / d + 6, 6) : mx == c.g ? (c.b - c.r) / d + 2 : (c.r - c.g) / d + 4);
}

void set(cairo_t *cr, const Rgb &c, double a = 1) { cairo_set_source_rgba(cr, c.r, c.g, c.b, a); }

} // namespace

std::string Rgb::hex() const
{
    char b[8];
    g_snprintf(b, sizeof b, "#%02x%02x%02x", unsigned(std::lround(std::clamp(r, 0.0, 1.0) * 255)), unsigned(std::lround(std::clamp(g, 0.0, 1.0) * 255)),
               unsigned(std::lround(std::clamp(this->b, 0.0, 1.0) * 255)));
    return b;
}

Palette palette(const Rgb &seed, bool dark)
{
    double h, s, l;
    toHsl(seed, &h, &s, &l);
    const double k = std::clamp(s * 1.6, 0.0, 1.0);   // a pale colour stays pale
    Palette p;
    if (!dark) {
        p.bg = hsl(h, 0.62 * k, 0.955);
        p.glow = hsl(h + 24, 0.85 * k, 0.875);
        p.ink = hsl(h, 0.38 * k, 0.12);
        double al = 0.46;
        do
            p.accent = hsl(h, 0.78 * k, al);
        while (contrast(p.accent, p.glow) < 4.6 && (al -= 0.01) > 0.08);
        p.soft = mix(p.bg, p.accent, 0.13);
    } else {
        p.bg = hsl(h, 0.30 * k, 0.095);
        p.glow = hsl(h + 24, 0.50 * k, 0.19);
        p.ink = hsl(h, 0.30 * k, 0.955);
        double al = 0.66;
        do
            p.accent = hsl(h, 0.85 * k, al);
        while (contrast(p.accent, p.glow) < 5.5 && (al += 0.01) < 0.95);
        p.soft = mix(p.bg, p.accent, 0.17);
    }
    p.dim = mix(p.ink, p.bg, 0.27);
    p.onAccent = contrast({1, 1, 1}, p.accent) >= 4.5 ? Rgb{1, 1, 1} : hsl(h, 0.4 * k, 0.08);
    return p;
}

bool seedOf(GdkTexture *t, Rgb *out)
{
    const int w = gdk_texture_get_width(t), h = gdk_texture_get_height(t);
    if (w < 1 || h < 1)
        return false;
    std::vector<guchar> px(size_t(w) * size_t(h) * 4);
    gdk_texture_download(t, px.data(), size_t(w) * 4);   // cairo's ARGB32
    constexpr int kBins = 24;
    double weight[kBins] = {}, sum[kBins][3] = {}, total = 0;
    const int step = std::max(1, std::min(w, h) / 64);
    int n = 0;
    for (int y = step / 2; y < h; y += step)
        for (int x = step / 2; x < w; x += step) {
            guint32 v;
            std::memcpy(&v, &px[(size_t(y) * size_t(w) + size_t(x)) * 4], 4);
            const Rgb c{((v >> 16) & 255) / 255.0, ((v >> 8) & 255) / 255.0, (v & 255) / 255.0};
            double hh, s, l;
            toHsl(c, &hh, &s, &l);
            const double chroma = std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b});
            ++n;
            if (chroma < 0.08)
                continue;
            const int b = std::min(kBins - 1, int(hh / 360 * kBins));
            weight[b] += chroma;
            total += chroma;
            sum[b][0] += c.r * chroma, sum[b][1] += c.g * chroma, sum[b][2] += c.b * chroma;
        }
    if (!n || total / n < 0.025)
        return false;
    int best = 0;
    double most = -1;
    for (int b = 0; b < kBins; ++b) {   // a hue and its neighbours count together
        const double s = weight[b] + 0.5 * (weight[(b + 1) % kBins] + weight[(b + kBins - 1) % kBins]);
        if (weight[b] > 0 && s > most)
            most = s, best = b;
    }
    *out = {sum[best][0] / weight[best], sum[best][1] / weight[best], sum[best][2] / weight[best]};
    return true;
}

// ============================================================================================
// texts
// ============================================================================================
std::string plain(JsonArray *rich)
{
    std::string s;
    for (guint i = 0; i < jlen(rich); ++i)
        s += jstr(jat(rich, i), "t");
    return s;
}

std::string markup(JsonArray *rich, const Rgb &accent)
{
    std::string s;
    for (guint i = 0; i < jlen(rich); ++i) {
        const std::string t = esc(jstr(jat(rich, i), "t"));
        s += jstr(jat(rich, i), "s").empty() ? t : "<span foreground=\"" + accent.hex() + "\">" + t + "</span>";
    }
    return s;
}

std::string family()
{
    gchar *name = nullptr;
    g_object_get(gtk_settings_get_default(), "gtk-font-name", &name, nullptr);
    PangoFontDescription *d = pango_font_description_from_string(name ? name : "Sans");
    const char *f = pango_font_description_get_family(d);
    std::string out = f && *f ? f : "Sans";
    pango_font_description_free(d);
    g_free(name);
    return out;
}

namespace {

PangoLayout *layout(PangoContext *ctx, const std::string &mk, double px, int weight, double width, bool words = false)
{
    PangoLayout *l = pango_layout_new(ctx);
    PangoFontDescription *d = pango_font_description_new();
    pango_font_description_set_family(d, family().c_str());
    pango_font_description_set_absolute_size(d, px * PANGO_SCALE);
    pango_font_description_set_weight(d, PangoWeight(weight));
    pango_layout_set_font_description(l, d);
    pango_font_description_free(d);
    if (width > 0)
        pango_layout_set_width(l, int(width * PANGO_SCALE));
    pango_layout_set_wrap(l, words ? PANGO_WRAP_WORD : PANGO_WRAP_WORD_CHAR);
    pango_layout_set_markup(l, mk.c_str(), -1);
    return l;
}

struct Size {
    double w, h;
};
Size sizeOf(PangoLayout *l)
{
    PangoRectangle r;
    pango_layout_get_extents(l, nullptr, &r);
    return {double(r.width) / PANGO_SCALE, double(r.height) / PANGO_SCALE};
}

// Text on a cairo surface; x is the left edge, the middle or the right edge (align 0, 0.5, 1). Returns its height.
double text(cairo_t *cr, const std::string &t, double x, double y, double px, int weight, const Rgb &c, double align = 0)
{
    PangoContext *ctx = pango_cairo_create_context(cr);
    PangoLayout *l = layout(ctx, esc(t), px, weight, -1);
    const Size s = sizeOf(l);
    set(cr, c);
    cairo_move_to(cr, x - s.w * align, y);
    pango_cairo_show_layout(cr, l);
    g_object_unref(l);
    g_object_unref(ctx);
    return s.h;
}

void rounded(cairo_t *cr, double x, double y, double w, double h, double r)
{
    r = std::min({r, w / 2, h / 2});
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -G_PI_2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, G_PI_2);
    cairo_arc(cr, x + r, y + h - r, r, G_PI_2, G_PI);
    cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI_2);
    cairo_close_path(cr);
}

} // namespace

double fitPx(PangoContext *ctx, const std::string &t, double width, int lines, double maxPx, double minPx, int weight)
{
    for (double px = maxPx; px > minPx; px -= std::max(1.0, px * 0.04)) {
        PangoLayout *l = layout(ctx, esc(t), px, weight, width, true);
        const bool ok = pango_layout_get_line_count(l) <= lines && sizeOf(l).w <= width + 0.5;
        g_object_unref(l);
        if (ok)
            return px;
    }
    return minPx;
}

// ============================================================================================
// pictures
// ============================================================================================
std::vector<std::string> pictures(JsonObject *p)
{
    std::vector<std::string> out;
    std::set<std::string> seen;
    auto add = [&](const std::string &k) {
        if (!k.empty() && seen.insert(k).second)
            out.push_back(k);
    };
    auto all = [&](JsonArray *a) {
        for (guint i = 0; i < jlen(a); ++i)
            add(jstr(jat(a, i), "image"));
    };
    add(jstr(p, "image"));
    add(jstr(jobj(p, "album"), "image"));
    all(jarr(p, "albums"));
    for (const char *k : {"performers", "groups"})
        for (guint i = 0; i < jlen(jarr(p, k)); ++i)
            all(jarr(jat(jarr(p, k), i), "albums"));
    all(jarr(p, "top"));
    all(jarr(p, "tiles"));
    all(jarr(p, "tracks"));
    for (guint i = 0; i < jlen(jarr(p, "moreImages")); ++i)
        add(jstrAt(jarr(p, "moreImages"), i));
    return out;
}

Mosaic mosaic(size_t n, bool wide)
{
    struct T {
        size_t need;
        int cols, rows;
        std::vector<std::pair<int, int>> big;
    };
    static const std::vector<T> square = {{16, 5, 5, {{0, 0}, {3, 1}, {1, 3}}}, {13, 4, 4, {{0, 0}}}, {10, 4, 4, {{0, 0}, {2, 2}}}, {6, 3, 3, {{0, 0}}},
                                          {4, 2, 2, {}}, {1, 1, 1, {}}},
                                flat = {{16, 7, 4, {{0, 0}, {5, 2}, {3, 0}, {1, 2}}}, {12, 6, 3, {{0, 0}, {3, 1}}}, {7, 5, 2, {{0, 0}}}, {5, 4, 2, {{0, 0}}},
                                        {3, 3, 1, {}}, {1, 1, 1, {}}};
    Mosaic m;
    if (n == 0)
        return m;
    const std::vector<T> &set = wide ? flat : square;
    const T &t = *std::find_if(set.begin(), set.end(), [n](const T &x) { return n >= x.need; });
    m.cols = t.cols;
    m.rows = t.rows;
    std::set<std::pair<int, int>> taken;
    for (const auto &[c, r] : t.big) {
        m.cells.push_back({c, r, 2});
        for (int i = 0; i < 4; ++i)
            taken.insert({c + i % 2, r + i / 2});
    }
    for (int r = 0; r < t.rows; ++r)
        for (int c = 0; c < t.cols; ++c)
            if (!taken.count({c, r}))
                m.cells.push_back({c, r, 1});
    return m;
}

// ============================================================================================
// drawn figures
// ============================================================================================
namespace {

const char *const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

// The first day of the week here: 0 Sunday, 1 Monday ...
int firstWeekday()
{
    const int first = nl_langinfo(_NL_TIME_FIRST_WEEKDAY)[0];
    const guint base = GPOINTER_TO_UINT(nl_langinfo(_NL_TIME_WEEK_1STDAY));
    return (((base == 19971201 ? 1 : 0) + first - 1) % 7 + 7) % 7;
}

int weekday(int y, int m, int d)   // 0 Sunday
{
    GDate g;
    g_date_clear(&g, 1);
    g_date_set_dmy(&g, GDateDay(d), GDateMonth(m), GDateYear(y));
    return int(g_date_get_weekday(&g)) % 7;
}
int daysIn(int y, int m) { return g_date_get_days_in_month(GDateMonth(m), GDateYear(y)); }

struct YearCalendar : Figure {
    std::set<std::string> played;
    std::string through;
    int year = 0;
    bool strip;
    double k;

    YearCalendar(JsonObject *cal, bool s, double scale) : strip(s), k(scale)
    {
        JsonArray *a = jarr(cal, "played");
        for (guint i = 0; i < jlen(a); ++i)
            played.insert(jstrAt(a, i));
        through = jstr(cal, "through");
        year = std::atoi((through.empty() ? jstr(cal, "from") : through).c_str());
    }
    double font() const { return 13 * k; }
    double pitch(double w) const { return w / 54.0; }
    int perRow(double w) const { return w >= 620 * k ? 6 : 4; }
    double monthGap() const { return 16 * k; }
    double monthW(double w) const { return (w - (perRow(w) - 1) * monthGap()) / perRow(w); }
    double monthH(double w) const { return font() * 1.7 + 6 * monthW(w) / 7; }
    double height(double w) const override
    {
        if (year <= 0)
            return 0;
        if (strip)
            return font() * 1.8 + 7 * pitch(w);
        const int rows = 12 / perRow(w);
        return rows * monthH(w) + (rows - 1) * 10 * k;
    }
    void day(cairo_t *cr, const Palette &p, int m, int d, double x, double y, double s) const
    {
        char iso[16];
        g_snprintf(iso, sizeof iso, "%04d-%02d-%02d", year, m, d);
        const bool on = played.count(iso), later = !through.empty() && through < iso;
        set(cr, on ? p.accent : p.soft, later ? 0.45 : 1);
        rounded(cr, x, y, s, s, s * 0.28);
        cairo_fill(cr);
    }
    void draw(cairo_t *cr, double w, const Palette &p) const override
    {
        if (year <= 0)
            return;
        const int first = firstWeekday();
        if (strip) {
            const double c = pitch(w), s = c * 0.8, top = font() * 1.8;
            const int lead = (weekday(year, 1, 1) - first + 7) % 7;
            int n = lead;
            for (int m = 1; m <= 12; ++m)
                for (int d = 1; d <= daysIn(year, m); ++d, ++n) {
                    if (d == 1)
                        text(cr, kMonths[m - 1], ((n + 6) / 7) * c, 0, font(), 600, p.dim);
                    day(cr, p, m, d, (n / 7) * c, top + (n % 7) * c, s);
                }
            return;
        }
        const double mw = monthW(w), c = mw / 7, s = c * 0.82;
        for (int m = 1; m <= 12; ++m) {
            const double x = ((m - 1) % perRow(w)) * (mw + monthGap()), y = ((m - 1) / perRow(w)) * (monthH(w) + 10 * k);
            text(cr, kMonths[m - 1], x, y, font(), 600, p.dim);
            const int lead = (weekday(year, m, 1) - first + 7) % 7;
            for (int d = 1; d <= daysIn(year, m); ++d)
                day(cr, p, m, d, x + ((lead + d - 1) % 7) * c, y + font() * 1.7 + ((lead + d - 1) / 7) * c, s);
        }
    }
};

struct MonthCalendar : Figure {
    std::set<int> played;
    int year, month;
    double k;

    MonthCalendar(JsonObject *cal, double scale) : year(int(jint(cal, "year"))), month(int(jint(cal, "month"))), k(scale)
    {
        JsonArray *a = jarr(cal, "played");
        for (guint i = 0; i < jlen(a); ++i)
            played.insert(int(json_array_get_int_element(a, i)));
    }
    bool ok() const { return year > 0 && month >= 1 && month <= 12; }
    int lead() const { return (weekday(year, month, 1) - firstWeekday() + 7) % 7; }
    double height(double w) const override { return ok() ? 24 * k + ((lead() + daysIn(year, month) + 6) / 7) * w / 7 : 0; }
    void draw(cairo_t *cr, double w, const Palette &p) const override
    {
        if (!ok())
            return;
        static const char *const names[] = {"S", "M", "T", "W", "T", "F", "S"};
        const double c = w / 7, s = c * 0.86, top = 24 * k;
        for (int i = 0; i < 7; ++i)
            text(cr, names[(i + firstWeekday()) % 7], i * c + s / 2, 0, 13 * k, 600, p.dim, 0.5);
        for (int d = 1; d <= daysIn(year, month); ++d) {
            const int n = lead() + d - 1;
            const double x = (n % 7) * c, y = top + (n / 7) * c;
            const bool on = played.count(d);
            set(cr, on ? p.accent : p.soft);
            rounded(cr, x, y, s, s, s * 0.28);
            cairo_fill(cr);
            const double px = s * 0.36;
            text(cr, std::to_string(d), x + s / 2, y + (s - px * 1.21) / 2, px, 700, on ? p.onAccent : p.dim, 0.5);
        }
    }
};

struct SoundBars : Figure {
    struct Part {
        int share;
        size_t source;
    };
    struct Bar {
        std::string label;
        int share;
        std::vector<Part> parts;
    };
    std::vector<Bar> bars;
    std::vector<std::string> sources;
    double k;

    SoundBars(JsonObject *page, double scale) : k(scale)
    {
        for (guint i = 0; i < jlen(jarr(page, "sources")); ++i)
            sources.push_back(jstrAt(jarr(page, "sources"), i));
        JsonArray *a = jarr(page, "bars");
        for (guint i = 0; i < jlen(a); ++i) {
            Bar b{jstr(jat(a, i), "label"), int(jint(jat(a, i), "share")), {}};
            JsonArray *ps = jarr(jat(a, i), "parts");
            for (guint n = 0; n < jlen(ps); ++n) {
                const auto at = std::find(sources.begin(), sources.end(), jstr(jat(ps, n), "label"));
                b.parts.push_back({int(jint(jat(ps, n), "share")), at == sources.end() ? 0 : size_t(at - sources.begin())});
            }
            bars.push_back(b);
        }
    }
    double legend() const { return sources.size() > 1 ? 40 * k : 0; }
    double height(double) const override { return bars.empty() ? 0 : bars.size() * 84 * k + legend() - 14 * k; }
    void draw(cairo_t *cr, double w, const Palette &p) const override
    {
        const double value = 96 * k, full = w - value, h = 38 * k;
        int most = 1;
        for (const Bar &b : bars)
            most = std::max(most, b.share);
        auto tone = [&](size_t source) { return source == 0 ? p.accent : mix(p.accent, p.bg, 0.52); };
        double y = 0;
        for (const Bar &b : bars) {
            text(cr, b.label, 0, y, 17 * k, 600, p.dim);
            const double top = y + 26 * k, len = b.share > 0 ? std::max(h * 0.35, full * b.share / most) : 0;
            if (len > 0) {
                cairo_save(cr);
                rounded(cr, 0, top, len, h, 10 * k);
                cairo_clip(cr);
                double x = 0;
                for (const Part &q : b.parts) {
                    const double pw = b.share > 0 ? len * q.share / b.share : 0;
                    set(cr, tone(q.source));
                    cairo_rectangle(cr, x, top, pw + 0.5, h);
                    cairo_fill(cr);
                    x += pw;
                }
                cairo_restore(cr);
            } else {
                set(cr, p.soft);
                rounded(cr, 0, top, h * 0.2, h, 4 * k);
                cairo_fill(cr);
            }
            text(cr, std::to_string(b.share) + "%", std::max(len, h * 0.2) + 12 * k, top + h / 2 - 17 * k, 28 * k, 800, p.ink);
            y += 84 * k;
        }
        if (legend() > 0) {
            double x = 0;
            y += 2 * k;
            for (size_t i = 0; i < sources.size(); ++i) {
                set(cr, tone(i));
                rounded(cr, x, y + 4 * k, 14 * k, 14 * k, 4 * k);
                cairo_fill(cr);
                PangoContext *ctx = pango_cairo_create_context(cr);
                PangoLayout *l = layout(ctx, esc(sources[i]), 16 * k, 500, -1);
                const double tw = sizeOf(l).w;
                g_object_unref(l);
                g_object_unref(ctx);
                text(cr, sources[i], x + 22 * k, y + 1 * k, 16 * k, 500, p.ink);
                x += 22 * k + tw + 26 * k;
            }
        }
    }
};

struct ShareBar : Figure {
    std::vector<int> shares;
    double k;
    ShareBar(std::vector<int> s, double scale) : shares(std::move(s)), k(scale) {}
    double height(double) const override { return 18 * k; }
    void draw(cairo_t *cr, double w, const Palette &p) const override
    {
        cairo_save(cr);
        rounded(cr, 0, 0, w, 18 * k, 9 * k);
        cairo_clip(cr);
        set(cr, p.soft);
        cairo_paint(cr);
        double x = 0;
        for (size_t i = 0; i < shares.size(); ++i) {
            const double pw = w * shares[i] / 100.0;
            set(cr, mix(p.accent, p.bg, std::min(0.80, 0.16 * double(i))));
            cairo_rectangle(cr, x, 0, std::max(0.0, pw - 2 * k), 18 * k);
            cairo_fill(cr);
            x += pw;
        }
        cairo_restore(cr);
    }
};

} // namespace

std::unique_ptr<Figure> yearCalendar(JsonObject *cal, bool strip, double scale) { return std::make_unique<YearCalendar>(cal, strip, scale); }
std::unique_ptr<Figure> monthCalendar(JsonObject *cal, double scale) { return std::make_unique<MonthCalendar>(cal, scale); }
std::unique_ptr<Figure> soundBars(JsonObject *page, double scale) { return std::make_unique<SoundBars>(page, scale); }
std::unique_ptr<Figure> shareBar(const std::vector<int> &shares, double scale) { return std::make_unique<ShareBar>(shares, scale); }

// ============================================================================================
// the card
// ============================================================================================
namespace {

// "Your Year" is "My Year" on a card; every other wording stays.
std::string mine(std::string s)
{
    for (size_t at = 0; (at = s.find("Your Year", at)) != std::string::npos; at += 7)
        s.replace(at, 9, "My Year");
    return s;
}

// A column of blocks between the eyebrow and the foot. Pictures shrink a little (ki), then the texts (kt), then both again, until everything fits.
class Card {
public:
    Card(cairo_t *cr, const Palette &p, const std::map<std::string, GdkTexture *> &pics, double w, bool tall)
        : m_cr(cr), m_p(p), m_w(w), m_tall(tall), m_ctx(pango_cairo_create_context(cr))
    {
        for (const auto &[key, tex] : pics) {
            const int tw = gdk_texture_get_width(tex), th = gdk_texture_get_height(tex);
            cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, tw, th);
            gdk_texture_download(tex, cairo_image_surface_get_data(s), size_t(cairo_image_surface_get_stride(s)));
            cairo_surface_mark_dirty(s);
            m_pics[key] = s;
        }
    }
    ~Card()
    {
        for (auto &[k, s] : m_pics)
            cairo_surface_destroy(s);
        g_object_unref(m_ctx);
    }
    Card(const Card &) = delete;
    Card &operator=(const Card &) = delete;

    void build(JsonObject *p, int year);
    void draw(double x, double top, double height)
    {
        m_ki = m_kt = 1;
        for (const auto &[ki, kt] : {std::pair{0.7, 0.84}, std::pair{0.45, 0.45}}) {
            while (total() > height && m_ki > ki)
                m_ki -= 0.02;
            while (total() > height && m_kt > kt)
                m_kt -= 0.02;
        }
        double y = top + std::max(0.0, (height - total()) / 2);
        bool first = true;
        for (const Block &b : m_blocks) {
            y += first ? 0 : b.gap * m_kt;
            first = false;
            b.draw(x, y);
            y += b.height();
        }
    }

private:
    struct Block {
        double gap;
        std::function<double()> height;
        std::function<void(double, double)> draw;
    };
    double total() const
    {
        double h = 0;
        for (size_t i = 0; i < m_blocks.size(); ++i)
            h += (i ? m_blocks[i].gap * m_kt : 0) + m_blocks[i].height();
        return h;
    }

    // ---- texts ----
    double para(const std::string &mk, double x, double y, double w, double px, int weight, const Rgb &c, bool paint) const
    {
        PangoLayout *l = layout(m_ctx, mk, px, weight, w);
        pango_layout_set_line_spacing(l, px > 60 ? 0.96f : 1.12f);
        const double h = sizeOf(l).h;
        if (paint) {
            set(m_cr, c);
            cairo_move_to(m_cr, x, y);
            pango_cairo_show_layout(m_cr, l);
        }
        g_object_unref(l);
        return h;
    }
    void words(const std::string &mk, double px, int weight, const Rgb &c, double gap)
    {
        if (mk.empty())
            return;
        m_blocks.push_back({gap, [=, this] { return para(mk, 0, 0, m_w, px * m_kt, weight, c, false); },
                            [=, this](double x, double y) { para(mk, x, y, m_w, px * m_kt, weight, c, true); }});
    }
    // A headline as big as fits in `lines` lines.
    void head(const std::string &plainText, const std::string &mk, double maxPx, int lines, double gap, const Rgb *c = nullptr, int weight = 800)
    {
        if (plainText.empty())
            return;
        const double px = fitPx(m_ctx, plainText, m_w, lines, maxPx, 40, weight);
        words(mk.empty() ? esc(plainText) : mk, px, weight, c ? *c : m_p.ink, gap);
    }
    void rich(JsonObject *p, const char *key, double px, int weight, const Rgb &c, double gap)
    {
        words(markup(jarr(p, key), m_p.accent), px, weight, c, gap);
    }
    void line(JsonObject *p, const char *key, double gap = 20) { words(esc(jstr(p, key)), 38, 500, m_p.dim, gap); }

    // ---- pictures ----
    void pic(const std::string &key, double x, double y, double s, bool round = false, double alpha = 1) const
    {
        cairo_save(m_cr);
        rounded(m_cr, x, y, s, s, round ? s / 2 : std::clamp(s * 0.05, 6.0, 26.0));
        cairo_clip(m_cr);
        const auto it = m_pics.find(key);
        if (it != m_pics.end()) {
            const double w = cairo_image_surface_get_width(it->second), h = cairo_image_surface_get_height(it->second), k = s / std::min(w, h);
            cairo_translate(m_cr, x - (w * k - s) / 2, y - (h * k - s) / 2);
            cairo_scale(m_cr, k, k);
            cairo_set_source_surface(m_cr, it->second, 0, 0);
            cairo_pattern_set_filter(cairo_get_source(m_cr), CAIRO_FILTER_BEST);
            cairo_pattern_set_extend(cairo_get_source(m_cr), CAIRO_EXTEND_PAD);
            cairo_paint_with_alpha(m_cr, alpha);
        } else {   // the cover fallback: a disc
            set(m_cr, m_p.soft);
            cairo_paint(m_cr);
            set(m_cr, m_p.dim, 0.55);
            cairo_set_line_width(m_cr, s * 0.03);
            for (double r : {0.20, 0.07}) {
                cairo_new_sub_path(m_cr);
                cairo_arc(m_cr, x + s / 2, y + s / 2, s * r, 0, 2 * G_PI);
                cairo_stroke(m_cr);
            }
        }
        cairo_restore(m_cr);
    }
    // A person: the photo, or the initials.
    void person(const std::string &name, const std::string &key, double size, double gap)
    {
        m_blocks.push_back({gap, [=, this] { return size * m_ki; }, [=, this](double x, double y) {
                                const double s = size * m_ki;
                                if (m_pics.count(key)) {
                                    pic(key, x, y, s, true);
                                    return;
                                }
                                set(m_cr, m_p.soft);
                                cairo_arc(m_cr, x + s / 2, y + s / 2, s / 2, 0, 2 * G_PI);
                                cairo_fill(m_cr);
                                text(m_cr, initials(name), x + s / 2, y + s / 2 - s * 0.36 * 0.6, s * 0.36, 800, m_p.accent, 0.5);
                            }});
    }
    struct Tile {
        std::string image, label;   // label: a month's square instead of a cover
        double alpha = 1;
        bool ring = false;
    };
    // Squares over the whole width; more columns while the pictures shrink.
    void wall(std::vector<Tile> t, int cols, double gap, double most = 448)
    {
        if (t.empty())
            return;
        auto grid = [=, this, n = t.size()](double *s, double *g) {
            int c = std::max(1, std::min(int(n), int(std::lround(cols / m_ki))));
            while (c < int(n) && n % size_t(c) == 1 && n > size_t(c))   // no lonely cover in the last row
                ++c;
            *g = c > 8 ? 10 : 16;
            *s = std::min((m_w - (c - 1) * *g) / c, most * m_ki);
            return c;
        };
        m_blocks.push_back({gap, [=, n = t.size()] {
                                double s, g;
                                const int c = grid(&s, &g), rows = int((n + size_t(c) - 1) / size_t(c));
                                return rows * s + (rows - 1) * g;
                            },
                            [=, this](double x, double y) {
                                double s, g;
                                const int c = grid(&s, &g);
                                for (size_t i = 0; i < t.size(); ++i) {
                                    const double tx = x + double(i % size_t(c)) * (s + g), ty = y + double(i / size_t(c)) * (s + g);
                                    if (!t[i].label.empty()) {
                                        set(m_cr, m_p.soft);
                                        rounded(m_cr, tx, ty, s, s, std::clamp(s * 0.05, 6.0, 26.0));
                                        cairo_fill(m_cr);
                                        text(m_cr, t[i].label, tx + s / 2, ty + s / 2 - s * 0.27 * 0.61, s * 0.27, 800, m_p.accent, 0.5);
                                        continue;
                                    }
                                    pic(t[i].image, tx, ty, s, false, t[i].alpha);
                                    if (t[i].ring) {
                                        set(m_cr, m_p.accent);
                                        cairo_set_line_width(m_cr, 6);
                                        rounded(m_cr, tx + 3, ty + 3, s - 6, s - 6, std::clamp(s * 0.05, 6.0, 26.0));
                                        cairo_stroke(m_cr);
                                    }
                                }
                            }});
    }
    static std::vector<Tile> tiles(JsonArray *a, size_t max = 1000)
    {
        std::vector<Tile> t;
        for (guint i = 0; i < jlen(a) && t.size() < max; ++i)
            t.push_back({jstr(jat(a, i), "image"), jstr(jat(a, i), "month"), jhas(jat(a, i), "played") && !jbool(jat(a, i), "played") ? 0.35 : 1, jbool(jat(a, i), "lead")});
        return t;
    }
    void plus(std::vector<Tile> &t, gint64 more) const
    {
        if (more > 0)
            t.push_back({"", "+" + fmtThousands(more)});
    }
    void covers(JsonArray *a, double gap)
    {
        const Mosaic m = mosaic(jlen(a), !m_tall);
        if (m.cells.empty())
            return;
        std::vector<std::string> keys;
        for (guint i = 0; i < jlen(a); ++i)
            keys.push_back(jstr(jat(a, i), "image"));
        const double g = 12;
        auto cell = [=, this] { return (std::min(m_w, m_w * (m_ki + (m.cols > m.rows ? 0.2 : 0.0))) - (m.cols - 1) * g) / m.cols; };
        m_blocks.push_back({gap, [=] { return m.rows * cell() + (m.rows - 1) * g; }, [=, this](double x, double y) {
                                const double s = cell();
                                for (size_t i = 0; i < m.cells.size() && i < keys.size(); ++i) {
                                    const auto &c = m.cells[i];
                                    pic(keys[i], x + c.col * (s + g), y + c.row * (s + g), c.span * s + (c.span - 1) * g);
                                }
                            }});
    }
    void figure(std::shared_ptr<Figure> f, double gap, double share = 1)   // share: of the card's width
    {
        if (f->height(m_w) <= 0)
            return;
        m_blocks.push_back({gap, [=, this] { return f->height(m_w * share * (share < 1 ? m_ki : 1)); }, [=, this](double x, double y) {
                                cairo_save(m_cr);
                                cairo_translate(m_cr, x, y);
                                f->draw(m_cr, m_w * share * (share < 1 ? m_ki : 1), m_p);
                                cairo_restore(m_cr);
                            }});
    }
    // [rank] cover, title over sub, value at the end.
    void row(const std::string &rank, const std::string &image, bool withImage, bool round, const std::string &title, const std::string &sub, const std::string &value, double cover,
             double gap)
    {
        auto lay = [=, this](double x, double y, bool paint) {
            const double s = withImage ? cover * m_kt : 0, rw = rank.empty() ? 0 : 74 * m_kt;
            double vw = 0;
            if (!value.empty()) {
                PangoLayout *l = layout(m_ctx, esc(value), 38 * m_kt, 800, -1);
                vw = sizeOf(l).w + 28;
                g_object_unref(l);
            }
            const double tx = x + rw + (s > 0 ? s + 28 * m_kt : 0), tw = m_w - (tx - x) - vw;
            const double h1 = para(esc(title), 0, 0, tw, 38 * m_kt, 700, m_p.ink, false), h2 = sub.empty() ? 0 : para(esc(sub), 0, 0, tw, 30 * m_kt, 500, m_p.dim, false);
            const double h = std::max(s, h1 + h2);
            if (paint) {
                const double ty = y + (h - h1 - h2) / 2;
                if (rw > 0)
                    text(m_cr, rank, x, y + h / 2 - 38 * m_kt * 0.61, 38 * m_kt, 800, m_p.accent);
                if (s > 0)
                    pic(image, x + rw, y + (h - s) / 2, s, round);
                para(esc(title), tx, ty, tw, 38 * m_kt, 700, m_p.ink, true);
                if (h2 > 0)
                    para(esc(sub), tx, ty + h1, tw, 30 * m_kt, 500, m_p.dim, true);
                if (vw > 0)
                    text(m_cr, value, x + m_w, y + h / 2 - 38 * m_kt * 0.61, 38 * m_kt, 800, m_p.accent, 1);
            }
            return h;
        };
        m_blocks.push_back({gap, [=] { return lay(0, 0, false); }, [=](double x, double y) { lay(x, y, true); }});
    }

    cairo_t *m_cr;
    Palette m_p;
    double m_w;
    bool m_tall;
    PangoContext *m_ctx;
    double m_kt = 1, m_ki = 1;
    std::map<std::string, cairo_surface_t *> m_pics;
    std::vector<Block> m_blocks;
};

std::string joined(const std::string &a, const std::string &b, const char *sep = " · ") { return a.empty() || b.empty() ? a + b : a + sep + b; }

void Card::build(JsonObject *p, int year)
{
    const std::string kind = jstr(p, "kind");
    JsonArray *albums = jarr(p, "albums");
    const Rgb &ac = m_p.accent;
    if (kind == "opening") {
        covers(albums, 0);
        head(mine(jstr(p, "headline")), "", 132, 3, 56);
        std::string lines;
        for (guint i = 0; i < jlen(jarr(p, "lines")); ++i)
            lines += (i ? "\n" : "") + jstrAt(jarr(p, "lines"), i);
        words(esc(lines), 44, 600, m_p.ink, 30);
        rich(p, "began", 38, 500, m_p.dim, 30);
    } else if (kind == "timeWellSpent") {
        head(jstr(p, "minutesText"), "", 330, 1, 0, &ac, 900);
        words(esc(jstr(p, "unit")), 62, 800, m_p.ink, 0);
        line(p, "comparison", 16);
        figure(yearCalendar(jobj(p, "calendar"), !m_tall, m_tall ? 2.1 : 1.7), 56);
        words(esc(jstr(p, "headline")), 48, 800, m_p.ink, 52);
        line(p, "streak", 12);
        line(p, "days", 6);
    } else if (kind == "topArtist") {
        person(jstr(p, "name"), jstr(p, "image"), 560, 0);
        head(jstr(p, "name"), "", 160, 3, 48);
        head(jstr(p, "time"), "", 96, 1, 24, &ac);
        line(p, "share", 6);
        rich(p, "discography", 38, 500, m_p.dim, 14);
        line(p, "also", 6);
        std::vector<Tile> t = tiles(albums, m_tall ? 20 : 9);
        plus(t, jint(p, "more") + gint64(jlen(albums)) - gint64(t.size()));
        wall(std::move(t), jlen(albums) > 10 ? 7 : 5, 44);
    } else if (kind == "soundedLike") {
        head(plain(jarr(p, "headline")), markup(jarr(p, "headline"), ac), 128, 5, 0);
        line(p, "line", 24);
        wall(tiles(albums), 2, 60);
    } else if (kind == "yourComposer") {
        person(jstr(p, "name"), jstr(p, "image"), 300, 0);
        head(jstr(p, "name"), "", 140, 3, 40);
        rich(p, "line", 38, 500, m_p.dim, 20);
        rich(p, "hook", 44, 700, m_p.ink, 30);
        for (guint i = 0; i < jlen(jarr(p, "performers")); ++i) {
            JsonObject *o = jat(jarr(p, "performers"), i);
            row("", "", false, false, jstr(o, "name"), "", jstr(o, "time"), 0, i ? 40 : 52);
            wall(tiles(jarr(o, "albums"), 5), 5, 18, 290);
        }
        if (JsonObject *o = jobj(p, "others"); o && !jstr(o, "name").empty())
            row("", "", false, false, jstr(o, "name"), jstr(o, "detail"), jstr(o, "time"), 0, 40);
    } else if (kind == "creditedPerformer") {
        person(jstr(p, "name"), jstr(p, "image"), 400, 0);
        head(jstr(p, "name"), "", 150, 3, 44);
        rich(p, "line", 44, 600, m_p.ink, 20);
        line(p, "summary", 16);
        for (guint i = 0; i < jlen(jarr(p, "groups")); ++i) {
            JsonObject *o = jat(jarr(p, "groups"), i);
            rich(o, "label", 42, 800, m_p.ink, i ? 36 : 52);
            wall(tiles(jarr(o, "albums")), 4, 18, 290);
        }
    } else if (kind == "genres") {
        head(plain(jarr(p, "headline")), markup(jarr(p, "headline"), ac), 92, 6, 0);
        rich(p, "line", 38, 500, m_p.dim, 24);
        std::vector<int> shares;
        JsonArray *top = jarr(p, "top"), *rest = jarr(p, "rest");
        for (guint i = 0; i < jlen(top); ++i)
            shares.push_back(int(jint(jat(top, i), "share")));
        for (guint i = 0; i < jlen(rest); ++i)
            shares.push_back(int(jint(jat(rest, i), "share")));
        figure(shareBar(shares, 2), 52);
        for (guint i = 0; i < jlen(top); ++i) {
            JsonObject *g = jat(top, i);
            row("", jstr(g, "image"), true, jbool(g, "round"), jstr(g, "name"), joined(jstr(g, "artist"), jstr(g, "album")), std::to_string(jint(g, "share")) + "%", 128, i ? 26 : 44);
        }
        std::string more;
        for (guint i = 0; i < jlen(rest); ++i)
            more = joined(more, jstr(jat(rest, i), "name") + " " + std::to_string(jint(jat(rest, i), "share")) + "%", ",  ");
        if (jint(p, "othersShare") > 0)
            more = joined(more, "others " + std::to_string(jint(p, "othersShare")) + "%", ",  ");
        words(esc(more), 34, 500, m_p.dim, 40);
    } else if (kind == "shelf" || kind == "startToFinish") {
        head(plain(jarr(p, "headline")), markup(jarr(p, "headline"), ac), 88, 6, 0);
        line(p, "line", 22);
        std::vector<Tile> t = tiles(kind == "shelf" ? jarr(p, "tiles") : albums);
        plus(t, jint(p, "more"));
        const int n = int(t.size());
        wall(std::move(t), n <= 4 ? 2 : n <= 9 ? 3 : n <= 20 ? 4 : n <= 40 ? 5 : n <= 70 ? 8 : 10, 56);
    } else if (kind == "biggestMonth") {
        head(jstr(p, "month"), "", 230, 1, 0, &ac, 900);
        words(esc(jstr(p, "headline")), 62, 800, m_p.ink, 0);
        rich(p, "line", 38, 500, m_p.dim, 20);
        figure(monthCalendar(jobj(p, "calendar"), 2), 48, m_tall ? 0.86 : 0.7);
        line(p, "through", 14);
        for (guint i = 0; i < jlen(albums); ++i) {
            JsonObject *a = jat(albums, i);
            row("", jstr(a, "image"), true, false, jstr(a, "title"), jstr(a, "artist"), jstr(a, "time"), 116, i ? 22 : 48);
        }
        line(p, "note", 24);
    } else if (kind == "soundOfYourYear") {
        head(jstr(p, "headline"), "", 140, 5, 0);
        line(p, "line", 24);
        figure(soundBars(p, 2.1), 72);
        line(p, "note", 40);
    } else if (kind == "topAlbums") {
        head(jstr(p, "headline"), "", 92, 3, 0);
        for (guint i = 0; i < jlen(albums); ++i) {
            JsonObject *a = jat(albums, i);
            if (i == 0) {
                wall({{jstr(a, "image"), "", 1, false}}, 1, 44, 780);
                words(esc(jstr(a, "title")), 58, 800, m_p.ink, 26);
                words(esc(jstr(a, "artist")), 38, 500, m_p.dim, 4);
                words(esc(jstr(a, "time")), 52, 800, ac, 10);
                line(a, "note", 4);
                continue;
            }
            row(std::to_string(i + 1), jstr(a, "image"), true, false, jstr(a, "title"), jstr(a, "artist"), jstr(a, "time"), 116, i == 1 ? 40 : 22);
        }
    } else if (kind == "topTracks") {
        JsonArray *t = jarr(p, "tracks");
        head(jstr(p, "eyebrow"), "", 128, 2, 0);
        line(p, "line", 16);
        bool any = false;
        const guint n = std::min<guint>(jlen(t), m_tall ? 12 : 7);
        for (guint i = 1; i < n; ++i)
            any = any || !jstr(jat(t, i), "image").empty();
        for (guint i = 0; i < n; ++i) {
            JsonObject *o = jat(t, i);
            row(std::to_string(jint(o, "rank")), jstr(o, "image"), any || (i == 0 && !jstr(o, "image").empty()), false, jstr(o, "title"), jstr(o, "artist"), jstr(o, "plays"),
                i == 0 ? 150 : 92, i == 0 ? 52 : i == 1 ? 34 : 24);
        }
    } else if (kind == "forNext") {
        JsonObject *a = jobj(p, "album");
        wall({{jstr(a, "image"), "", 1, false}}, 1, 0, 780);
        head(jstr(a, "title"), "", 128, 4, 52);
        words(esc(joined(jstr(a, "artist"), jstr(p, "year"))), 44, 600, m_p.dim, 16);
        words(esc(jstr(p, "headline")), 48, 800, ac, 44);
        rich(p, "reason", 40, 500, m_p.ink, 10);
    } else if (kind == "endCredits") {
        head(jstr(p, "headline"), "", 330, 1, 0, &ac, 900);
        for (guint i = 0; i < jlen(jarr(p, "rows")); ++i) {
            JsonObject *r = jat(jarr(p, "rows"), i);
            words(esc(jstr(r, "role")), 34, 600, m_p.dim, i ? 34 : 30);
            words(esc(jstr(r, "name")), 66, 800, m_p.ink, 0);
        }
    } else {
        head(jstr(p, "fact"), "", 128, 6, 0);
    }
    (void)year;
}

} // namespace

GdkTexture *drawCard(JsonObject *page, int year, const Palette &p, const std::map<std::string, GdkTexture *> &pics, int width, int height)
{
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width, height);
    cairo_t *cr = cairo_create(surface);
    set(cr, p.bg);
    cairo_paint(cr);
    cairo_pattern_t *g = cairo_pattern_create_radial(width * 0.92, height * 0.04, 0, width * 0.92, height * 0.04, height * 0.72);
    cairo_pattern_add_color_stop_rgba(g, 0, p.glow.r, p.glow.g, p.glow.b, 1);
    cairo_pattern_add_color_stop_rgba(g, 1, p.glow.r, p.glow.g, p.glow.b, 0);
    cairo_set_source(cr, g);
    cairo_paint(cr);
    cairo_pattern_destroy(g);

    const bool tall = height > width * 1.5;
    const double margin = 84, top = tall ? 120 : 76, foot = tall ? 120 : 72;   // a story's top and bottom are under the app's own controls
    const std::string kind = jstr(page, "kind");
    double y = top;
    if (kind != "opening" && kind != "topTracks")   // those two have it as the headline
        y += text(cr, jstr(page, "eyebrow"), margin, y, 40, 700, p.accent) + (tall ? 36 : 22);
    double bottom = height - foot;
    if (kind != "opening") {
        bottom -= 46;
        text(cr, "My Year On Record " + std::to_string(year), margin, bottom, 34, 700, p.dim);
        bottom -= tall ? 44 : 28;
    }
    {
        Card c(cr, p, pics, width - 2 * margin, tall);
        c.build(page, year);
        c.draw(margin, y, bottom - y);
    }
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    const size_t stride = size_t(cairo_image_surface_get_stride(surface));
    GBytes *bytes = g_bytes_new(cairo_image_surface_get_data(surface), stride * size_t(height));
    GdkTexture *t = gdk_memory_texture_new(width, height, GDK_MEMORY_DEFAULT, bytes, stride);
    g_bytes_unref(bytes);
    cairo_surface_destroy(surface);
    return t;
}

// ---- the dialog ----------------------------------------------------------------------------
namespace {

struct CardDialog {
    JsonNode *page = nullptr;
    int year = 0;
    Palette pal;
    bool story = true;
    std::map<std::string, GdkTexture *> pics;
    size_t waiting = 0;
    GdkTexture *card = nullptr;
    guint redraw = 0;
    GtkWidget *picture = nullptr, *frame = nullptr, *actions = nullptr;
    AdwDialog *dialog = nullptr;

    ~CardDialog()
    {
        if (redraw)
            g_source_remove(redraw);
        for (auto &[k, t] : pics)
            g_object_unref(t);
        g_clear_object(&card);
        json_node_unref(page);
    }
    void draw()
    {
        g_clear_object(&card);
        card = drawCard(jobj(page), year, pal, pics, 1080, story ? 1920 : 1350);
        gtk_picture_set_paintable(GTK_PICTURE(picture), GDK_PAINTABLE(card));
        gtk_aspect_frame_set_ratio(GTK_ASPECT_FRAME(frame), 1080.0f / (story ? 1920 : 1350));
        gtk_widget_set_sensitive(actions, waiting == 0);   // a card is shared with all its pictures
    }
    void drawSoon()
    {
        if (!redraw)
            redraw = g_idle_add(+[](gpointer p) -> gboolean {
                auto *c = static_cast<CardDialog *>(p);
                c->redraw = 0;
                c->draw();
                return G_SOURCE_REMOVE;
            }, this);
    }
    void save()
    {
        std::string name = "Year On Record " + std::to_string(year) + " - " + jstr(jobj(page), "eyebrow");
        std::replace(name.begin(), name.end(), '/', '-');
        const char *pics_ = g_get_user_special_dir(G_USER_DIRECTORY_PICTURES);
        const std::string dir = pics_ ? pics_ : std::string(g_get_home_dir()) + "/Pictures";
        std::string path = dir + "/" + name + ".png";
        for (int n = 2; g_file_test(path.c_str(), G_FILE_TEST_EXISTS); ++n)
            path = dir + "/" + name + " (" + std::to_string(n) + ").png";
        const char *folder = std::strrchr(dir.c_str(), '/');
        const std::string saved = std::string("Saved to ") + (folder && folder[1] ? folder + 1 : dir.c_str()) + ".";
        if (sandboxBlocks("a file to save the card: " + path)) {
            app().toast(saved);
            return;
        }
        // Written through GIO with "create": a file that appeared since is not overwritten either.
        g_mkdir_with_parents(dir.c_str(), 0755);
        GBytes *png = gdk_texture_save_to_png_bytes(card);
        GFile *f = g_file_new_for_path(path.c_str());
        GFileOutputStream *out = g_file_create(f, G_FILE_CREATE_NONE, nullptr, nullptr);
        bool ok = out && g_output_stream_write_all(G_OUTPUT_STREAM(out), g_bytes_get_data(png, nullptr), g_bytes_get_size(png), nullptr, nullptr, nullptr);
        if (out)
            ok = g_output_stream_close(G_OUTPUT_STREAM(out), nullptr, nullptr) && ok;
        g_clear_object(&out);
        g_object_unref(f);
        g_bytes_unref(png);
        app().toast(ok ? saved : "The card couldn’t be saved.");
    }
};

} // namespace

void openCard(JsonObject *page, int year, const Palette &p)
{
    auto *c = new CardDialog;
    c->page = json_node_new(JSON_NODE_OBJECT);
    json_node_set_object(c->page, page);
    c->year = year;
    c->pal = p;
    AdwDialog *d = c->dialog = adw_dialog_new();
    gtk_widget_set_name(GTK_WIDGET(d), "yor-card");
    g_object_set_data_full(G_OBJECT(d), "card", c, +[](gpointer x) { delete static_cast<CardDialog *>(x); });
    adw_dialog_set_title(d, "Share card");
    adw_dialog_set_content_width(d, 480);
    adw_dialog_set_content_height(d, 780);

    GtkWidget *tv = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), adw_header_bar_new());
    GtkWidget *col = vbox(sp::m);
    setMargins(col, sp::s, sp::l, sp::l, sp::l);
    GtkWidget *format = adw_toggle_group_new();
    gtk_widget_set_name(format, "yor-card-format");
    for (const auto &[id, title] : {std::pair{"story", "Story 9:16"}, std::pair{"feed", "Feed 4:5"}}) {
        AdwToggle *t = adw_toggle_new();
        adw_toggle_set_name(t, id);
        adw_toggle_set_label(t, title);
        adw_toggle_group_add(ADW_TOGGLE_GROUP(format), t);
    }
    adw_toggle_group_set_active_name(ADW_TOGGLE_GROUP(format), "story");
    gtk_widget_set_halign(format, GTK_ALIGN_CENTER);
    on(format, "notify::active-name", [c, format] {
        c->story = g_strcmp0(adw_toggle_group_get_active_name(ADW_TOGGLE_GROUP(format)), "feed") != 0;
        c->draw();
    });
    setStepAction(format, [format](const std::string &id) { adw_toggle_group_set_active_name(ADW_TOGGLE_GROUP(format), id.c_str()); });
    gtk_box_append(GTK_BOX(col), format);

    c->picture = gtk_picture_new();
    gtk_picture_set_content_fit(GTK_PICTURE(c->picture), GTK_CONTENT_FIT_FILL);   // the frame keeps the shape
    gtk_picture_set_can_shrink(GTK_PICTURE(c->picture), TRUE);
    gtk_picture_set_alternative_text(GTK_PICTURE(c->picture), (jstr(page, "eyebrow") + ". " + jstr(page, "fact")).c_str());
    gtk_widget_set_name(c->picture, "yor-card-picture");
    gtk_widget_set_overflow(c->picture, GTK_OVERFLOW_HIDDEN);
    gtk_widget_add_css_class(c->picture, "yor-card-frame");
    setStepAction(c->picture, [c](const std::string &tag) {   // act:yor-card-picture=<tag>: a test run keeps the card itself, at its exact size
        const std::string &out = app().shot.out;
        if (sandboxed() && out.size() > 4)
            gdk_texture_save_to_png(c->card, (out.substr(0, out.size() - 4) + "-" + tag + ".png").c_str());
    });
    c->frame = gtk_aspect_frame_new(0.5f, 0.5f, 1080.0f / 1920, FALSE);
    gtk_aspect_frame_set_child(GTK_ASPECT_FRAME(c->frame), c->picture);
    gtk_widget_set_vexpand(c->frame, TRUE);
    gtk_box_append(GTK_BOX(col), c->frame);

    GtkWidget *grid = c->actions = gtk_grid_new();
    gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
    gtk_grid_set_column_spacing(GTK_GRID(grid), sp::s);
    gtk_grid_set_row_spacing(GTK_GRID(grid), sp::s);
    auto action = [](const char *icon, const char *text, const char *name, std::function<void()> fn) {
        GtkWidget *b = gtk_button_new();
        GtkWidget *bc = adw_button_content_new();
        adw_button_content_set_icon_name(ADW_BUTTON_CONTENT(bc), icon);
        adw_button_content_set_label(ADW_BUTTON_CONTENT(bc), text);
        gtk_button_set_child(GTK_BUTTON(b), bc);
        gtk_widget_set_name(b, name);
        onClick(b, std::move(fn));
        return b;
    };
    GtkWidget *save = action("document-save-symbolic", "Save image", "yor-card-save", [c] { c->save(); });
    gtk_widget_add_css_class(save, "suggested-action");
    gtk_grid_attach(GTK_GRID(grid), save, 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), action("edit-copy-symbolic", "Copy image", "yor-card-copy", [c] { app().toast(copyPicture(c->card) ? "Card copied." : "The card couldn’t be copied."); }), 1, 0, 1, 1);
    int at = 0;
    for (const SocialService &s : socialServices()) {
        const std::string id = s.id, post = "My Year On Record " + std::to_string(year);
        gtk_grid_attach(GTK_GRID(grid), socialButton(s, "yor-card", [c, id, post] { sharePicture(id, c->card, post); }), at++, 1, 1, 1);
    }
    for (GtkWidget *b = gtk_widget_get_first_child(grid); b; b = gtk_widget_get_next_sibling(b))
        gtk_widget_set_size_request(b, -1, 40);
    gtk_box_append(GTK_BOX(col), grid);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), col);
    adw_dialog_set_child(d, withDialogToasts(d, tv));
    adw_dialog_set_focus(d, save);

    const std::vector<std::string> keys = pictures(page);
    c->waiting = keys.size();
    for (const std::string &key : keys)
        app().art.load(key, 600, "1by1", G_OBJECT(d), [c, key](GdkTexture *t) {
            c->pics[key] = GDK_TEXTURE(g_object_ref(t));
            --c->waiting;
            c->drawSoon();
        }, [c] {
            --c->waiting;
            c->drawSoon();
        });
    c->draw();
    app().present(d);
}

} // namespace loom::gtk::yor
