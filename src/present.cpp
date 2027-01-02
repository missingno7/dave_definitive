#include "present.h"
#include <algorithm>
#include <cstring>
#include <span>
#include <stdexcept>

namespace {
using def::IndexBlend;
using def::IndexedBitmap;
using def::IndexedCatalog;
uint64_t image_key(unsigned mode, size_t id) { return uint64_t(mode) * 65536 + uint16_t(id); }
uint64_t picture_key(unsigned mode, size_t id) { return 0x100000000ull + (uint64_t(mode) << 24) + id; }
uint64_t font_key(unsigned mode) { return 0x400000000ull + mode; }

std::span<const data_image> images_of(const data_presentation& data, unsigned mode) {
    if (mode == DATA_MODE_EGA)
        return {data.ega_resources, data.ega_resource_count};
    const auto& tileset = mode == DATA_MODE_CGA ? data.cga_tileset : data.vga_tileset;
    return {tileset.resources, tileset.resource_count};
}
std::span<const data_picture> pictures_of(const data_presentation& data, unsigned mode) {
    return {data.picfiles[mode].pictures, data.picfiles[mode].picture_count};
}
present_image describe(const IndexedCatalog& catalog, uint64_t key, const data_image& image) {
    const auto* art = catalog.find(key);
    if (!art)
        throw std::invalid_argument("missing Dave image");
    return {image.width, image.height, image.kind, art};
}
const present_image* image(const present* p, int id) {
    const auto& images = p->images[p->mode];
    return id >= 0 && size_t(id) < images.size() ? &images[size_t(id)] : nullptr;
}
} // namespace
IndexedCatalog import_art(const data_presentation& data) {
    IndexedCatalog catalog;
    const auto add = [&](uint64_t key, const data_image& im) {
        catalog.add(key, im.stored_width, im.stored_height, {im.pixels, im.pixel_count});
    };
    for (unsigned mode = 0; mode < DATA_MODE_COUNT; ++mode) {
        const auto images = images_of(data, mode);
        for (size_t i = 0; i < images.size(); ++i)
            add(image_key(mode, i), images[i]);
        const auto pictures = pictures_of(data, mode);
        for (size_t i = 0; i < pictures.size(); ++i)
            add(picture_key(mode, i), pictures[i].image);
        const auto& file = data.picfiles[mode];
        catalog.add(font_key(mode), DATA_FONT_WIDTH, DATA_FONT_HEIGHT, {file.font_pixels, file.font_pixel_count});
    }
    return catalog;
}
def::LogicalSize present_size(const present* p, int id) {
    const auto* im = image(p, id);
    return im ? def::LogicalSize{double(im->width), double(im->height)} : def::LogicalSize{};
}
static int shifted_id(const struct present* p, int id, int x) {
    return id + (uint16_t(x) & present_shift_mask(p->mode)) / 2;
}

static int aligned_x(const struct present* p, int x) {
    /* Picture/XOR routines sign-extend after the logical shift. The lowest
     * pixel bit is deliberately ignored on CGA/EGA: only even shifts exist. */
    if (p->mode == DATA_MODE_EGA)
        return x >= 0 ? x / 8 * 8 : -((-x + 7) / 8) * 8;
    if (p->mode == DATA_MODE_CGA)
        return x >= 0 ? x / 4 * 4 : -((-x + 3) / 4) * 4;
    return x;
}

/* The opaque/masked blitters do not clip horizontally. Their rows can spill
 * into the next scanline. Express that as a linear pixel position, without
 * adapter registers or a DOS memory image. Off-screen writes are discarded. */
static uint8_t read_pixel(const struct present* p, int x, int y) {
    int at = y * PRESENT_WIDTH + x;
    return at >= 0 && at < PRESENT_PIXELS ? p->pixels[at] : 0;
}

static void write_pixel(struct present* p, int x, int y, unsigned v) {
    int at = y * PRESENT_WIDTH + x;
    if (at >= 0 && at < PRESENT_PIXELS) {
        p->pixels[at] = (uint8_t)v;
    }
}

int present_sprite_id(const struct present* p, int set, int frame) {
    const struct data_constants* c = p->constants;
    unsigned m = p->mode;
    if (set >= 0 && set < 13 && frame >= 0 && frame < 4)
        return c->g_sprite_sets[set][m][frame];
    switch (set) {
    case SPRITE_SHOT_B0:
        return c->g_spr_shot_b0[m];
    case SPRITE_SHOT_B1:
        return c->g_spr_shot_b1[m];
    case SPRITE_MONSTER: {
        static const int base[3] = {0x7D, 0xC5, 0x59}, step[3] = {2, 4, 1};
        return base[m] + step[m] * frame;
    }
    case SPRITE_STATUS:
        return frame >= 0 && frame < c->g_status_row_len
                   ? c->g_status_tiles[m * (unsigned)c->g_status_row_len + (unsigned)frame]
                   : -1;
    case SPRITE_WARP_LEFT:
        return c->g_spr_warp_left[m];
    case SPRITE_WARP_RIGHT:
        return c->g_spr_warp_right[m];
    case SPRITE_METER_LABEL:
        return c->g_spr_meter_label[m];
    case SPRITE_METER_BAR:
        return c->g_spr_meter_bar[m];
    default:
        return -1;
    }
}

int present_tile_image(const present* p, int number) {
    return number < present_tile_count ? number : int(p->images[p->mode].size()) - 256 + number;
}

static int set_dave(struct present* p, int set, int frame) {
    const struct data_constants* c = p->constants;
    unsigned m = p->mode;
    switch (set) {
    case -1:
        p->dave_sprite = c->g_spr_dave_front[m];
        p->dave_mask = c->g_mask_dave_front[m];
        break;
    case -2:
        p->dave_sprite = c->g_spr_jump_left[m];
        p->dave_mask = c->g_mask_jump_left[m];
        break;
    case -3:
        p->dave_sprite = c->g_spr_jump_right[m];
        p->dave_mask = c->g_mask_jump_right[m];
        break;
    default:
        if (set < 0 || set >= 12 || frame < 0 || frame >= 4)
            return 0;
        p->dave_sprite = c->g_sprite_sets[set][m][frame];
        p->dave_mask = c->g_sprite_sets[set + 1][m][frame];
        break;
    }
    return 1;
}

void present_init(present* p, const data_bundle& bundle, unsigned mode, const IndexedCatalog* catalog) {
    const auto& data = bundle.presentation;
    *p = {};
    p->catalog = catalog;
    p->constants = &bundle.constants;
    p->mode = mode;
    for (unsigned m = 0; m < DATA_MODE_COUNT; ++m) {
        // Only VGA carries raw 6-bit components. Match the reference PNG conversion.
        for (size_t i = 0; i < p->palettes[m].size(); ++i) {
            const auto& c = data.palettes[m].rgb[i];
            p->palettes[m][i] = m == DATA_MODE_VGA ? def::rgb6(c[0], c[1], c[2], def::Expansion::ScaleFloor)
                                                   : def::Color{c[0], c[1], c[2]};
        }
        for (const auto& im : images_of(data, m))
            p->images[m].push_back(describe(*catalog, image_key(m, p->images[m].size()), im));
        for (const auto& picture : pictures_of(data, m))
            p->pictures[m].push_back(describe(*catalog, picture_key(m, p->pictures[m].size()), picture.image));
    }
    set_dave(p, -1, 0);
}

// The VGA/EGA/CGA row address can spill horizontally into adjacent rows.
static void spill(present* p, int x, int y, const def::IndexedBitmap& image, int rows,
                  int top = 0, int bottom = PRESENT_HEIGHT, const def::IndexedBitmap* mask = nullptr) {
    if (rows < 0 || rows > image.height ||
        (mask && (mask->width != image.width || mask->height != image.height)))
        throw std::invalid_argument("invalid Dave stamp rows or mask");
    for (int sy = 0; sy < rows; ++sy) {
        const auto row = std::int64_t(y) + sy;
        if (row < top || row >= bottom) continue;
        const auto start = row * PRESENT_WIDTH + x;
        const int left = int(std::clamp(-start, std::int64_t{0}, std::int64_t(image.width)));
        const int right = int(std::clamp(PRESENT_WIDTH * PRESENT_HEIGHT - start,
                                         std::int64_t{0}, std::int64_t(image.width)));
        if (left >= right) continue;
        const auto* source = image.pixels.data() + sy * image.width + left;
        auto* output = p->pixels + (start + left);
        if (!mask) std::copy_n(source, right - left, output);
        else {
            const auto* bits = mask->pixels.data() + sy * image.width + left;
            for (int sx = 0; sx < right - left; ++sx)
                output[sx] = std::uint8_t((output[sx] & bits[sx]) | source[sx]);
        }
    }
}

static int tile(present* p, int col, int row, int id) {
    id = present_tile_image(p, uint8_t(id));
    const auto* im = image(p, id);
    if (!im || im->kind != DATA_IMAGE_TILE)
        return 0;
    col = uint8_t(col);
    row = uint8_t(row);
    if (row >= LEVEL_ROWS)
        return 0;
    spill(p, col * 16, (row + 1) * 16, *im->art, row == LEVEL_ROWS - 1 ? 6 : 16);
    return 1;
}

static int blit(present* p, int x, int y, int id, int xor_pixels) {
    const auto* im = image(p, shifted_id(p, id, x));
    if (!im || im->kind != DATA_IMAGE_SPRITE)
        return 0;
    if (p->mode != DATA_MODE_EGA && (uint16_t)y >= 200)
        return 1;
    x = aligned_x(p, x);
    int h = uint8_t(im->height);
    if (p->mode != DATA_MODE_EGA)
        h = std::min(h, PRESENT_HEIGHT - y);
    if (h && xor_pixels)
        def::stamp({p->pixels, PRESENT_WIDTH, PRESENT_HEIGHT}, x, y, {im->art->pixels, im->art->width, h}, {.blend = IndexBlend::Xor});
    else spill(p, x, y, *im->art, h);
    return 1;
}

int present_masked(present* p, int x, int y, int sprite, int mask) {
    const auto* im = image(p, shifted_id(p, sprite, x));
    const auto* ma = image(p, shifted_id(p, mask, x));
    if (!im || !ma || im->kind != DATA_IMAGE_SPRITE || ma->kind != DATA_IMAGE_SPRITE || im->height != ma->height)
        return 0;
    if (p->mode != DATA_MODE_EGA)
        y = uint8_t(y);
    else if ((uint16_t)y >= 166)
        return 1;
    x = aligned_x(p, x);
    spill(p, x, y, *im->art, uint8_t(im->height), p->mode == DATA_MODE_CGA ? 14 : 13, 166, ma->art);
    return 1;
}

static int saved_pixel(const present& p, int x, int y) {
    const auto& s = p.saved;
    const int column = s.x + y * PRESENT_WIDTH + x;
    // Above the screen Dave's byte-sized Y is past the last VGA line. The
    // original then finds the background through the words after its line table.
    return p.mode == DATA_MODE_VGA ? uint16_t(p.constants->vga_rows[s.y] + column)
                                   : s.y * PRESENT_WIDTH + column;
}

static int save_under(struct present* p, int x, int y) {
    const auto* mask = image(p, shifted_id(p, p->dave_mask, x));
    if (!mask || y < 0 || y > UINT8_MAX)
        return 0;
    auto& s = p->saved;
    s.x = aligned_x(p, x);
    s.y = y;
    s.mask = mask;
    s.pixels.clear();
    for (int sy = 0; sy < mask->height; sy++)
        for (int sx = 0; sx < mask->art->width; sx++)
            s.pixels.push_back(uint8_t(read_pixel(p, saved_pixel(*p, sx, sy), 0) & ~mask->art->at(sx, sy)));
    return 1;
}

static void restore_under(struct present* p) {
    const auto& s = p->saved;
    if (!s.mask)
        return;
    auto saved = s.pixels.begin();
    for (int y = 0; y < s.mask->height; y++)
        for (int x = 0; x < s.mask->art->width; x++) {
            const int pixel = saved_pixel(*p, x, y);
            write_pixel(p, pixel, 0, (read_pixel(p, pixel, 0) & s.mask->art->at(x, y)) | *saved++);
        }
}

static void borders(struct present* p) {
    static const int rows[4] = {12, 13, 167, 168};
    for (int r = 0; r < 4; r++)
        for (int x = 0; x < PRESENT_WIDTH; x++) {
            unsigned v = p->mode == DATA_MODE_VGA   ? p->constants->BarPattern[x % 32]
                         : p->mode == DATA_MODE_CGA ? 3u
                                                    : (read_pixel(p, x, rows[r]) & 8u) | 7u;
            write_pixel(p, x, rows[r], v);
        }
    if (p->mode == DATA_MODE_EGA) {
        /* Original starts BX at 39, then writes 40 bytes at each of these
         * offsets. Keep this misplaced plane-3 clear, rather than fixing it. */
        static const int plane3_rows[4] = {6, 7, 83, 84};
        for (int r = 0; r < 4; r++)
            for (int x = 39 * 8; x < 79 * 8; x++)
                write_pixel(p, x, plane3_rows[r], read_pixel(p, x, plane3_rows[r]) & 7u);
    }
}

IndexedBitmap present_glyph(const present& screen, unsigned mode, unsigned ch, bool inverse) {
    const auto* font = screen.catalog->find(font_key(mode));
    if (!font || ch >= 128)
        throw std::invalid_argument("Invalid Dave glyph");
    const unsigned mask = !inverse ? 0 : mode == DATA_MODE_CGA ? 3 : mode == DATA_MODE_EGA ? 15 : 255;
    int gx = int(ch % 16) * 8, gy = int(ch / 16) * 8;
    IndexedBitmap glyph{8, 8, std::vector<uint8_t>(64)};
    for (int sy = 0; sy < 8; ++sy)
        for (int sx = 0; sx < 8; ++sx) {
            unsigned v = font->pixels[(gy + sy) * DATA_FONT_WIDTH + gx + sx];
            if (mode == DATA_MODE_EGA)
                v = (v & 1u) ? 15u : 0u;
            glyph.pixels[sy * 8 + sx] = uint8_t(v ^ mask);
        }
    return glyph;
}

int present_char(present* p, int x, int y, unsigned ch) {
    if (ch >= 128 || y < 0 || y >= 25)
        return 0;
    auto glyph = present_glyph(*p, p->mode, ch, p->text_inverse);
    p->page.glyph(p->mode, x, y, ch, p->text_inverse);
    spill(p, x * 8, y * 8, glyph, glyph.height);
    return 1;
}

int present_string(struct present* p, const char* text) {
    for (; *text; text++) {
        if (*text == '\n') {
            p->text_y++;
            p->text_x = p->text_left;
        } else if (*text == '\r')
            p->text_x = p->text_left;
        else if (!present_char(p, p->text_x++, p->text_y, (uint8_t)*text))
            return 0;
    }
    return 1;
}

int present_window(struct present* p, int x1, int y1, int x2, int y2) {
    if (x1 > x2 || y1 > y2)
        return 0;
    // A bottom prompt leaves animated world tiles running. Help panels
    // own their embedded tile draws until the next level view.
    p->page.window = y1 * 8 < 166;
    if (p->page.window)
        p->page.panel = {x1 * 8, y1 * 8, (x2 + 1 - x1) * 8, (y2 + 1 - y1) * 8};
    std::erase_if(p->page.overlay.objects, [&](const auto& obj) {
        return obj.position.x >= x1 * 8 && obj.position.y >= y1 * 8 &&
               obj.position.x + obj.size.width <= (x2 + 1) * 8 &&
               obj.position.y + obj.size.height <= (y2 + 1) * 8;
    });
    p->win_x1 = (int16_t)x1;
    p->win_y1 = (int16_t)y1;
    p->win_x2 = (int16_t)x2;
    p->win_y2 = (int16_t)y2;
    present_char(p, x1, y1, 1);
    for (int x = x1 + 1; x < x2; x++)
        present_char(p, x, y1, 2);
    present_char(p, x2, y1, 3);
    for (int y = y1 + 1; y < y2; y++) {
        present_char(p, x1, y, 4);
        for (int x = x1 + 1; x < x2; x++)
            present_char(p, x, y, ' ');
        present_char(p, x2, y, 5);
    }
    present_char(p, x1, y2, 6);
    for (int x = x1 + 1; x < x2; x++)
        present_char(p, x, y2, 7);
    present_char(p, x2, y2, 8);
    p->text_x = p->text_left = (int16_t)(x1 + 1);
    p->text_y = (int16_t)(y1 + 1);
    return 1;
}

int present_clear_window(struct present* p) {
    for (int y = p->win_y1; y <= p->win_y2; y++)
        for (int x = p->win_x1; x <= p->win_x2; x++)
            if (!present_char(p, x, y, ' '))
                return 0;
    return 1;
}

int present_picture(present* p, int x, int y, unsigned picture) {
    const auto& pictures = p->pictures[p->mode];
    if (picture >= pictures.size() || y < 0 || y + pictures[picture].height > PRESENT_HEIGHT)
        return 0;
    spill(p, aligned_x(p, x), y, *pictures[picture].art, pictures[picture].height);
    return 1;
}

static int print_text(struct present* p, int id, int parameter) {
    const char* text = game_text(id);
    if (!*text)
        return 0;
    if (id == TEXT_GOOD_WORK) {
        char msg[sizeof("good work! only 9 more to go!")];
        memcpy(msg, text, sizeof(msg));
        msg[16] = (char)('0' + parameter);
        return present_string(p, msg);
    }
    return present_string(p, text);
}

/* CONFIG.C print_key_name: bit 7 is ignored; 0x59 is the original F12 quirk. */
static int key_name(struct present* p, int key) {
    static constexpr struct { int key; const char* name; } names[] = {
        {1, "ESC"}, {14, "BKSP"}, {15, "TAB"}, {28, "ENTER"}, {29, "CTRL"}, {42, "LSHIFT"}, {54, "RSHIFT"},
        {55, "PRTSC"}, {56, "ALT"}, {57, "SPACE"}, {58, "CAPSLK"}, {69, "NUMLK"}, {70, "SCRLLK"},
        {71, "HOME"}, {73, "PGUP"}, {79, "END"}, {81, "PGDN"}, {82, "INS"}, {83, "DEL"}, {87, "F11"},
        {89, "F12"},
    };
    key &= 0x7F;
    for (const auto& item : names)
        if (item.key == key)
            return present_string(p, item.name);
    if (key >= 59 && key <= 68)
        return present_string(p, ("F" + std::to_string(key - 58)).c_str());
    return present_char(p, p->text_x++, p->text_y, (uint8_t)p->constants->g_scan_ascii[key]);
}

static int hiscore_row(struct present* p, const struct score_record* s) {
    char digits[6], initials[4], level[4] = "";
    for (int i = 0; i < 5; i++)
        digits[i] = (char)(uint8_t)('0' + s->digits[i]);
    digits[5] = 0;
    memcpy(initials, s->initials, 3);
    initials[3] = 0;
    if (s->level == 11)
        memcpy(level, "won", 4);
    else if (s->level == 10)
        memcpy(level, "10", 3);
    else {
        level[0] = (char)('0' + s->level);
        level[1] = 0;
    }
    if (!present_string(p, digits))
        return 0;
    p->text_x = 0x13;
    if (!present_string(p, initials))
        return 0;
    p->text_x = (int16_t)(s->level == 11 ? 0x1A : 0x1B);
    return present_string(p, level) && present_string(p, "\n\n\r");
}

int present_apply(struct present* p, const struct draw_cmd* cmd, const struct frame_output* out) {
    int a = cmd->a, b = cmd->b, c = cmd->c, d = cmd->d;
    switch (cmd->op) {
    case DRAW_TILE:
        if (!tile(p, a, b, c))
            return 0;
        p->page.tile(p->mode, a, b, c);
        return 1;
    case DRAW_XOR_SPRITE: {
        const int id = present_sprite_id(p, c, d);
        if (!blit(p, a, b, id, 1))
            return 0;
        if (c >= SPRITE_STATUS && c <= SPRITE_METER_BAR)
            p->page.status(*p, c, d, id, a, b);
        return 1;
    }
    case DRAW_MASKED_SPRITE: {
        const int id = present_sprite_id(p, c, d), mask = present_sprite_id(p, c + 1, d);
        if (!present_masked(p, a, b, id, mask))
            return 0;
        p->page.masked(*p, shifted_id(p, id, a), shifted_id(p, mask, a), aligned_x(p, a), b);
        return 1;
    }
    case DRAW_CHAR:
        return present_char(p, a == -1 ? p->text_x : a, b == -1 ? p->text_y : b, (unsigned)c);
    case DRAW_TEXT_WINDOW:
        return present_window(p, a, b, c, d);
    case DRAW_CLEAR_TEXT_WINDOW:
        return present_clear_window(p);
    case DRAW_KEY_NAME:
        return key_name(p, a);
    case DRAW_PIC: {
        if (c == PIC_CONFIG && d >= 0) {
            if (!present_picture(p, a, b, unsigned(d)))
                return 0;
            p->page.picture(*p, unsigned(d), aligned_x(p, a), b, false);
            return 1;
        }
        int id;
        if (c == PIC_DIGIT && d >= 0 && d <= 9)
            id = p->constants->g_tile_digit0[p->mode] + d;
        else if (c == PIC_TITLE_ANIM && d >= 0 && d < 4)
            id = p->constants->g_title_anim_tiles[p->mode * 4 + (unsigned)d];
        else
            return 0;
        if (!blit(p, a, b, id, 0))
            return 0;
        if (c == PIC_DIGIT)
            p->page.digit(*p, id, a, b);
        else
            p->page.picture(*p, unsigned(id), a, b, true);
        return 1;
    }
    case DRAW_ERASE_DAVE:
        restore_under(p);
        p->player_visible = false;
        return 1;
    case DRAW_DAVE:
        // A fall through the floor (level 8) and a jump through the ceiling
        // can both wrap the byte-sized Y coordinate. DrawMasked clips at
        // PLAY_BOTTOM, but VGA still restores the masked background.
        if (b >= 166 && b <= UINT8_MAX) {
            p->saved.mask = nullptr;
            p->player_visible = false;
            return p->mode != DATA_MODE_VGA || save_under(p, a, b);
        }
        if (!save_under(p, a, b) || !present_masked(p, a, b, p->dave_sprite, p->dave_mask))
            return 0;
        p->player_visible = true;
        p->player_x = a;
        p->player_y = b;
        p->player_image = p->dave_sprite;
        p->player_mask = p->dave_mask;
        return 1;
    case DRAW_SET_DAVE_SPRITE:
        return set_dave(p, a, b);
    case DRAW_LEVEL_VIEW: {
        if (!out || c < 0 || c >= out->n_views || c >= OUTPUT_MAX_VIEWS || b < 0 || b > 80)
            return 0;
        p->page.window = false;
        p->page.panel = {};
        p->page.tiles.objects.clear();
        p->page.overlay.objects.clear();
        for (int row = 0; row < LEVEL_ROWS; row++)
            for (int col = 0; col < VIEW_COLUMNS; col++)
                if (!tile(p, col, row, out->views[c][row][col]))
                    return 0;
        return 1;
    }
    case DRAW_VIEW_BORDERS:
        borders(p);
        p->page.borders(p->mode);
        return 1;
    case DRAW_SET_VIDEO_MODE:
        /* a is the original g_video_mode (1 CGA, 2 EGA, 3 VGA). Zero
         * arguments from older game producers mean the selected mode. */
        if (a >= 1 && a <= 3)
            p->mode = (unsigned)(a - 1);
        p->page.reset();
        memset(p->pixels, 0, sizeof(p->pixels));
        p->player_visible = false;
        return 1;
    case DRAW_TEXT_CURSOR:
        if (a != -1)
            p->text_x = (int16_t)a;
        if (b != -1)
            p->text_y = (int16_t)b;
        if (c != -1)
            p->text_left = (int16_t)c;
        return 1;
    case DRAW_TEXT_XOR:
        p->text_inverse = a != 0;
        return 1;
    case DRAW_PRINT_STRING:
        return print_text(p, a, b);
    case DRAW_CENTERED_WINDOW: {
        int x = 19 - a / 2, y = 11 - b / 2;
        return present_window(p, x, y, x + a + 2, y + b + 2);
    }
    case DRAW_HISCORE_ROW:
        return out && a >= 0 && a < SCORE_ENTRIES && c >= 0 && c < out->n_score_rows &&
                       c < OUTPUT_MAX_SCORE_ROWS
                   ? hiscore_row(p, &out->score_rows[c])
                   : 0;
    default:
        return 0;
    }
}

int present_frame(struct present* p, const struct frame_output* out, unsigned* failed_command) {
    for (unsigned i = 0; i < out->n_draws; ++i)
        if (!present_apply(p, &out->draws[i], out)) {
            if (failed_command)
                *failed_command = i;
            return 0;
        }
    return 1;
}
