#include <curses.h>
#include <locale.h>
#include <string>
#include <cstring>
#include <vector>
#include <unordered_map>
#include <random>
using namespace std;

// Symbol types that can be displayed
// Depend on the pixels life value
// The less life pixel has, the lighter its symbol is
enum class SymbolType { FULL, DARK, MEDIUM, LIGHT, BLANK };

class ConfigBuilder;

// Config that is set after launchin()g the program
class Config {
private:
    // How long a pixel lives
    int pixel_max_life = 1000;
    // How fast a pixel darkens and goes blank
    int expire_rate = 10;
    // Symbol variants for each pixel darkness level
    unordered_map<SymbolType, wchar_t> symbol_types;
    // Colors of pixels
    vector<short> colors;
    // Whether or not to use random colors
    // if this is true, then colors are not taken from the colors vector,
    //but rather picked randomly from all colors supported by terminal
    bool randomize_colors = false;

    Config() {
        symbol_types.insert(make_pair(SymbolType::FULL, L'█'));
        symbol_types.insert(make_pair(SymbolType::DARK, L'▓'));
        symbol_types.insert(make_pair(SymbolType::MEDIUM, L'▒'));
        symbol_types.insert(make_pair(SymbolType::LIGHT, L'░'));
        symbol_types.insert(make_pair(SymbolType::BLANK, L' '));

        colors = {COLOR_RED, COLOR_YELLOW, COLOR_GREEN, COLOR_BLUE, COLOR_CYAN, COLOR_MAGENTA};
    }

    friend ConfigBuilder;

public:
    int get_pixel_max_life() const {
        return pixel_max_life;
    }

    int get_expire_rate() const {
        return expire_rate;
    }

    const unordered_map<SymbolType, wchar_t> get_symbol_types() const {
        return symbol_types;
    }

    wchar_t get_symbol_for(const SymbolType& type) const {
        return symbol_types.at(type);
    }

    short get_color() const {
        if (randomize_colors) {
            //TODO: pick a random color from available ones
            return -999;
        }
        //TODO: true random with seed
        return colors[rand() % colors.size()];
    }
};

class ConfigBuilder {
private:
    Config* config;

public:
    ConfigBuilder() {
        config = new Config();
    }

    ConfigBuilder* set_pixel_max_life(int val) {
        if (val > 0) {
            config->pixel_max_life = val;
        }
        return this;
    }

    ConfigBuilder* set_expire_rate(int val) {
        if (val > 0) {
            config->expire_rate = val;
        }
        return this;
    }

    ConfigBuilder* set_symbol_type(pair<SymbolType, wchar_t> val) {
        config->symbol_types.insert(val);
        return this;
    }

    Config* build() const {
        return config;
    }
};

class Pixel {
private:
    int life;
    int expire_rate;
    wchar_t symbol;
    short color;

    Pixel() {};

public:
    // Fabric methods
    static Pixel empty(const Config& config) {
        Pixel p;
        p.set_life(0);
        p.set_expire_rate(config.get_expire_rate());
        p.set_symbol(config.get_symbol_for(SymbolType::BLANK));
        p.set_color(config.get_color());
        return p;
    }
    static Pixel full(const Config& config) {
        Pixel p;
        p.set_life(config.get_pixel_max_life());
        p.set_expire_rate(config.get_expire_rate());
        p.set_symbol(config.get_symbol_for(SymbolType::FULL));
        p.set_color(config.get_color());
        return p;
    }

    void set_life(int val) {
        life = val;
    }
    int get_life() const {
        return life;
    }

    void set_expire_rate(int val) {
        expire_rate = val;
    }
    int get_expire_rate() const {
        return expire_rate;
    }

    void set_symbol(wchar_t val) {
        symbol = val;
    }
    wchar_t get_symbol() const {
        return symbol;
    }

    void set_color(short val) {
        color = val;
    }
    short get_color() const {
        return color;
    }

    void tick() {
        life = max(0, life - expire_rate);
    }
};

class Frame {
private:
    struct MousePos {
        int y = -1;
        int x = -1;
    };

    const Config* config;
    // 0-indexed, equal grid dimension + 1
    //note that a pixel cannot be drawn at max_y or max_x
    //the maximum legitemate coordinates for a pixel are
    //max_y - 1 and max_x - 1
    int max_y;
    int max_x;
    // 1st coord = y, 2nd coord = x
    vector<vector<Pixel>> grid;
    MousePos last_mouse_pos;

    // Initialize grid
    void init() {
        for (int y = 0; y < max_y; y++) {
            grid.push_back({});
            for (int x = 0; x < max_x; x++) {
                grid[y].push_back(Pixel::empty(*config));
            }
        }
    }

public:
    Frame(const Config* config, int max_y, int max_x) {
        this->config = config;
        this->max_x = max_x;
        this->max_y = max_y;
        init();
    }

    void tick(int y, int x) {
        if (y < 0 || y >= max_y || x < 0 || x >= max_x) {
            return;
        }
        grid[y][x].tick();
    }

    void tick_all() {
        for (int y = 0; y < max_y; y++) {
            for (int x = 0; x < max_x; x++) {
                tick(y, x);
            }
        }
    }

    void draw_pixel(int y, int x, const Pixel* pixel = nullptr) {
        if (y < 0 || y >= max_y || x < 0 || x >= max_x) return;
        if (pixel) {
            grid[y][x] = *pixel;
            return;
        }
        grid[y][x] = Pixel::full(*config);
    }

    //TODO: доделать (не смешивать обязанности)
    void on_mouse_event(const MEVENT& ev) {
        if (ev.y < 0 || ev.y >= max_y || ev.x < 0 || ev.x >= max_x) return;
        if (ev.y == last_mouse_pos.y && ev.x == last_mouse_pos.x) return;
        last_mouse_pos = {ev.y, ev.x};
        draw_pixel(ev.y, ev.x);
    }

    void refresh_frame() {
        for (int y = 0; y < max_y; y++) {
            for (int x = 0; x < max_x; x++) {
                const Pixel& pixel = grid[y][x];
                wchar_t wstr[2] = {pixel.get_symbol(), L'\0'};
                mvaddwstr(y, x, wstr);
            }
        }
        refresh();
    }
};

void main_cycle(Frame& f) {
    int ch;
    while ((ch = getch()) != 'q') {
        f.tick_all();
        if (ch == KEY_MOUSE) {
            MEVENT ev;
            if (getmouse(&ev) == OK) {
                f.on_mouse_event(ev);
            }
        }
        f.refresh_frame();
    }
}

int main() {
    setlocale(LC_ALL, "");
    initscr();
    keypad(stdscr, TRUE);
    mousemask(REPORT_MOUSE_POSITION, nullptr);
    start_color();
    use_default_colors();
    cbreak();
    noecho();
    const Config* conf = (new ConfigBuilder())->build();
    Frame frame(conf, getmaxy(stdscr), getmaxx(stdscr));
    main_cycle(frame);
    endwin();
}