// The menus of the CHAT tab (IDEAS 19.313; the tab itself is chat.cpp):
//
// - The "..." of every entry, yours, the model's, a note's or a card's: shown while the pointer is over
//   the entry (Ctrl+. opens the newest one's). Said aloud in the voice chosen, or stopped; the voice, its
//   speed and its pitch; saved as a sound; copied; its words changed; kept for training; and a card's own
//   buttons.
// - The + beside the box: files given, a model folder plugged in, the models, the voice, the log saved.
// - The models (Ctrl+K): every one there is, of every kind, from cli/model_catalogue.hpp. Enter uses the
//   one chosen: a text model to talk with, a picture or melody model for DRAW, a voice to speak.
//
// Up and Down choose a row, Enter does it, Left and Right change a row that has a value, Page Up and
// Page Down go to the entry before or after, Esc closes.
#include "hallway.hpp"

#include "dialogs.hpp"
#include "speech.hpp"
#include "strings.hpp"
#include "ui_style.hpp"

#include "cli/dictionaries.hpp"
#include "cli/train.hpp"
#include "sieve/paths.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <fstream>
#include <sstream>

namespace hallway::hall {

namespace fs = std::filesystem;
using sieve::from_u8;
using sieve::u8;
using Catalogue = sieve::cli::CatalogueModel;

namespace {
constexpr float kRow = 24, kListRow = 36;

void SDLCALL chat_folder_picked(void* user, const char* const* files, int)
{
    if (files && files[0]) static_cast<Hallway*>(user)->chat_folder_chosen(files[0]);
}

void SDLCALL chat_files_picked(void* user, const char* const* files, int)
{
    std::vector<std::string> paths;
    for (const char* const* f = files; f && *f; ++f) paths.push_back(*f);
    if (!paths.empty()) static_cast<Hallway*>(user)->chat_picked(paths);
}

// A folder beside the programs for what CHAT writes, made where it is not there yet.
fs::path beside(const char* name)
{
    const fs::path exe = sieve::cli::executable_dir();
    const fs::path dir = (exe.empty() ? fs::path(".") : exe) / name;
    fs::create_directories(dir);
    return dir;
}

std::string kind_of(const Catalogue& m) { return tr(std::string("chat.models.kind.") + sieve::cli::kind_name(m.kind)); }
} // namespace

std::vector<fs::path> Hallway::paths_of(const std::string& known)
{
    std::vector<fs::path> out;
    std::istringstream in(known);
    for (std::string p; std::getline(in, p, '|');)
        if (!p.empty()) out.push_back(from_u8(p));
    return out;
}

SDL_FPoint Hallway::chat_pointer() const
{
    if (chat_point_) return *chat_point_;
    if (SDL_GetMouseFocus() != window_) return {-1, -1};
    float x = 0, y = 0;
    SDL_GetMouseState(&x, &y);
    SDL_FPoint at{x, y};
    SDL_RenderCoordinatesFromWindow(r_, x, y, &at.x, &at.y);
    return at;
}

void Hallway::chat_click_at(float x, float y)
{
    if (!chat_open_) return;
    chat_point_ = SDL_FPoint{x, y};
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.x = x, e.button.y = y;
    chat_event(e);
}

void Hallway::chat_folder_chosen(const std::string& path)
{
    std::lock_guard<std::mutex> lock(chat_mx_);
    chat_plug_ = path;
}

std::string Hallway::chat_words(const ChatEntry& e) const
{
    using K = ChatEntry::Kind;
    switch (e.kind)
    {
    case K::You: return e.text;
    case K::It: return e.model.empty() && !e.corrected ? printable(e.text) : e.text;
    case K::Note: return e.text;
    case K::File: return e.name + ", " + e.file_kind + (e.weighing.empty() ? "" : "\n" + e.weighing);
    case K::Picture: return e.heading() + "\n" + e.address;
    case K::Place: return e.title + "\n" + e.address;
    }
    return std::string();
}

// ---- the "..." and the +

std::vector<Hallway::ChatMenuRow> Hallway::chat_menu_rows() const
{
    std::vector<ChatMenuRow> rows;
    if (!chat_menu_) return rows;
    const VoiceChoice v = voice_choice();
    auto voice_rows = [&] {
        rows.push_back({"voice", tr("chat.menu.voice"), v.name.empty() ? tr("value.voice.own") : v.name});
        rows.push_back({"speed", tr("chat.menu.speed"), std::to_string(v.speed) + "%"});
        rows.push_back({"pitch", tr("chat.menu.pitch"), std::to_string(v.pitch) + "%"});
    };
    if (!chat_menu_->entry)
    {
        rows.push_back({"files", tr("chat.menu.files"), ""});
        rows.push_back({"plug", tr("chat.menu.plug"), ""});
        rows.push_back({"models", tr("chat.menu.models"), ""});
        rows.push_back({"replies", tr("item.text_to_voice"), tr(text_to_voice() ? "value.on" : "value.off")});
        voice_rows();
        rows.push_back({"log", tr("chat.menu.log"), ""});
        return rows;
    }
    if (*chat_menu_->entry >= chat_.size()) return rows;
    using K = ChatEntry::Kind;
    const ChatEntry& e = chat_[*chat_menu_->entry];
    rows.push_back({"say", saying() ? tr("chat.menu.stop") : tr("chat.menu.say"), ""});
    voice_rows();
    rows.push_back({"wav", tr("chat.menu.wav"), ""});
    rows.push_back({"copy", tr("chat.menu.copy"), ""});
    if (e.kind == K::You) rows.push_back({"again", tr("chat.menu.again"), ""});
    if (e.kind == K::You || e.kind == K::It)
    {
        rows.push_back({"fix", tr("chat.menu.fix"), ""});
        rows.push_back({"keep", tr("chat.menu.keep"), ""});
    }
    if (e.kind == K::File || e.kind == K::Picture || e.kind == K::Place) rows.push_back({"go", tr("chat.go"), ""});
    if (e.kind == K::File) rows.push_back({"item", tr("chat.item"), ""});
    if (e.kind == K::Picture && e.melody()) rows.push_back({"play", tr("chat.play"), ""});
    if (e.kind == K::File || e.kind == K::Picture) rows.push_back({"save", tr("chat.save"), ""});
    return rows;
}

void Hallway::chat_menu_open(std::optional<size_t> entry)
{
    chat_list_ = false;
    chat_menu_ = ChatMenu{entry, 0};
}

void Hallway::chat_menu_do(const std::string& id, int dir)
{
    if (!chat_menu_) return;
    const std::optional<size_t> entry = chat_menu_->entry;
    // The rows with a value: changed, the menu left open.
    if (id == "voice" || id == "speed" || id == "pitch" || id == "replies")
    {
        VoiceChoice v = voice_choice();
        const int by = dir ? dir : 1;
        if (id == "voice") v.name = next_voice(v.name, by);
        else if (id == "speed") v.speed = std::clamp(v.speed + 5 * by, 50, 200);
        else if (id == "pitch") v.pitch = std::clamp(v.pitch + 5 * by, 50, 200);
        else set_text_to_voice(!text_to_voice());
        set_voice_choice(v);
        if (chat_choice_) chat_choice_();
        return;
    }
    if (dir) return; // (Left and Right do nothing on a row that only does something)
    if (id == "say") // (left open too: the voice can be set and tried again)
    {
        if (saying()) stop_saying();
        else if (!sieve_voice_available() && !speech_available()) chat_note(tr("chat.voice.none"));
        else if (*entry < chat_.size()) say_now(chat_words(chat_[*entry]));
        return;
    }
    chat_menu_.reset();
    if (id == "files") open_file_dialog(chat_files_picked, this, window_, nullptr, 0, nullptr, true, false, this);
    else if (id == "plug") open_folder_dialog(chat_folder_picked, this, window_, nullptr, false, this);
    else if (id == "models") chat_list_open();
    else if (id == "log") chat_save_log("");
    if (!entry || *entry >= chat_.size()) return;
    const ChatEntry& e = chat_[*entry];
    if (id == "copy") SDL_SetClipboardText(chat_words(e).c_str());
    else if (id == "again") chat_text_ = e.text;
    else if (id == "fix")
    {
        if (chat_editing_) chat_edit_context(); // (out of that first)
        if (!chat_fixing_) chat_text_was_ = chat_text_;
        chat_text_ = chat_words(e);
        chat_fixing_ = entry;
    }
    else if (id == "keep") chat_keep(*entry);
    else if (id == "wav")
    {
        try
        {
            std::vector<uint8_t> wav;
            const std::string words = chat_words(e);
            busy(tr("chat.speaking"), [&] { wav = spoken_wav(words); });
            fs::path to;
            const fs::path dir = beside("chat-sounds");
            for (int n = 1; to.empty() || fs::exists(to); ++n) to = dir / ("message-" + std::to_string(n) + ".wav");
            std::ofstream out(to, std::ios::binary);
            out.write(reinterpret_cast<const char*>(wav.data()), std::streamsize(wav.size()));
            if (!out.flush()) throw std::runtime_error(u8(to));
            chat_note(trf("chat.wav.saved", {u8(to)}));
        }
        catch (const std::exception& ex)
        {
            chat_note(trf("chat.wav.failed", {ex.what()}));
        }
    }
    else if (id == "go") chat_act(*entry, ChatAct::Go);
    else if (id == "item") chat_act(*entry, ChatAct::Item);
    else if (id == "play") chat_act(*entry, ChatAct::Play);
    else if (id == "save") chat_act(*entry, ChatAct::Save);
}

// An answer is kept with what it answered, as the model is given them: a line each. chat-kept is a folder
// of text, so `sieve ai-train --record` (or the harness, a new run from a folder) trains on it.
void Hallway::chat_keep(size_t entry)
{
    using K = ChatEntry::Kind;
    std::string text;
    if (chat_[entry].kind == K::It)
        for (size_t i = entry; i-- > 0;)
            if (chat_[i].kind == K::You)
            {
                text = chat_[i].text + "\n";
                break;
            }
    text += chat_words(chat_[entry]) + "\n\n";
    try
    {
        const fs::path to = beside("chat-kept") / "kept.txt";
        std::ofstream out(to, std::ios::binary | std::ios::app);
        out << text;
        if (!out.flush()) throw std::runtime_error(u8(to));
        chat_note(trf("chat.kept", {u8(to)}));
    }
    catch (const std::exception& ex)
    {
        chat_note(trf("chat.kept.failed", {ex.what()}));
    }
}

bool Hallway::chat_menu_event(const SDL_Event& e, const SDL_FPoint& at)
{
    const bool click = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT;
    if (!chat_menu_ && !chat_list_)
    {
        if (!click) return false;
        for (const auto& [r, i] : chat_dots_)
            if (SDL_PointInRectFloat(&at, &r))
            {
                chat_menu_open(i);
                return true;
            }
        return false;
    }
    if (e.type == SDL_EVENT_TEXT_INPUT) return true; // (nothing typed while a menu is open)
    const std::vector<ChatMenuRow> rows = chat_menu_rows();
    if (chat_menu_ && rows.empty())
    {
        chat_menu_.reset();
        return true;
    }
    const int n = chat_list_ ? int(chat_models_all_.size()) + 2 : int(rows.size());
    int& row = chat_list_ ? chat_list_row_ : chat_menu_->row;
    row = std::clamp(row, 0, n - 1);
    if (e.type == SDL_EVENT_MOUSE_WHEEL)
    {
        row = std::clamp(row - (e.wheel.y > 0 ? 1 : e.wheel.y < 0 ? -1 : 0), 0, n - 1);
        return true;
    }
    if (click)
    {
        for (const auto& [r, i] : chat_list_ ? chat_list_rects_ : chat_menu_rects_)
            if (SDL_PointInRectFloat(&at, &r))
            {
                row = int(i);
                if (chat_list_) chat_list_use(i);
                else
                {
                    // A value's "<" and ">": the right end of the row, its left half down and its right half up.
                    const bool value = !rows[i].value.empty();
                    chat_menu_do(rows[i].id, value && at.x < r.x + r.w * 0.75f && at.x > r.x + r.w / 2 ? -1 : value ? 1 : 0);
                }
                return true;
            }
        // Anywhere else closes it; the "..." and the + of the one that is open as well.
        chat_menu_.reset();
        chat_list_ = false;
        return true;
    }
    if (e.type != SDL_EVENT_KEY_DOWN) return false;
    switch (e.key.key)
    {
    case SDLK_ESCAPE:
        chat_menu_.reset();
        chat_list_ = false;
        break;
    case SDLK_UP: row = (row + n - 1) % n; break;
    case SDLK_DOWN: row = (row + 1) % n; break;
    case SDLK_LEFT:
    case SDLK_RIGHT:
        if (!chat_list_ && !rows[size_t(row)].value.empty()) chat_menu_do(rows[size_t(row)].id, e.key.key == SDLK_LEFT ? -1 : 1);
        break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        if (chat_list_) chat_list_use(size_t(row));
        else chat_menu_do(rows[size_t(row)].id, 0);
        break;
    case SDLK_PAGEUP:
    case SDLK_PAGEDOWN:
        if (chat_list_) row = std::clamp(row + (e.key.key == SDLK_PAGEUP ? -8 : 8), 0, n - 1);
        else if (chat_menu_->entry)
        {
            const size_t i = *chat_menu_->entry;
            if (e.key.key == SDLK_PAGEUP && i > 0) chat_menu_->entry = i - 1;
            if (e.key.key == SDLK_PAGEDOWN && i + 1 < chat_.size()) chat_menu_->entry = i + 1;
        }
        break;
    default: break;
    }
    return true;
}

void Hallway::draw_chat_menu(float x, float top, float w, float bottom)
{
    const std::vector<ChatMenuRow> rows = chat_menu_rows();
    chat_menu_rects_.clear();
    if (rows.empty()) return;
    const SDL_Color ink = ui_ink(theme()), white = ui_text(), grey = ui_quiet();
    const SDL_Color ground = ui_ground(theme());
    const float mw = std::min(w, 380.0f), mh = kRow * float(rows.size()) + 12;
    // Beside what it is of: under the "..." where there is room, else above it; the +'s above the +.
    SDL_FRect of = chat_plus_;
    if (chat_menu_->entry)
    {
        of = {x + w - 34, (top + bottom) / 2 - mh / 2, 34, 0}; // (scrolled away: in the middle)
        for (const auto& [r, i] : chat_dots_)
            if (i == *chat_menu_->entry) of = r;
    }
    float mx = chat_menu_->entry ? of.x + of.w - mw : of.x, my = of.y + of.h + 4;
    if (my + mh > bottom) my = of.y - mh - 4;
    mx = std::clamp(mx, x, x + w - mw), my = std::max(top, std::min(my, bottom - mh));
    const SDL_FRect box{mx, my, mw, mh};
    SDL_SetRenderDrawColor(r_, ground.r / 4, ground.g / 4, ground.b / 4, 255);
    ui_fill(r_, &box);
    SDL_SetRenderDrawColor(r_, ink.r, ink.g, ink.b, 255);
    ui_frame(r_, &box);
    const SDL_FPoint at = chat_pointer();
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const SDL_FRect r{mx + 6, my + 6 + kRow * float(i), mw - 12, kRow};
        chat_menu_rects_.push_back({r, i});
        if (SDL_PointInRectFloat(&at, &r) || int(i) == chat_menu_->row)
        {
            SDL_SetRenderDrawColor(r_, ink.r, ink.g, ink.b, int(i) == chat_menu_->row ? 80 : 40);
            ui_fill(r_, &r);
        }
        const std::string value = rows[i].value.empty() ? std::string() : "< " + rows[i].value + " >";
        const float vw = value.empty() ? 0 : text_width(value, 1) + 12;
        text(r.x + 10, r.y + 8, fit(rows[i].label, r.w - 20 - vw, 1), 1, white);
        if (!value.empty()) text(r.x + r.w - vw, r.y + 8, value, 1, grey);
    }
}

// ---- the models

void Hallway::chat_list_open()
{
    chat_menu_.reset();
    busy(tr("chat.loading"), [&] { chat_models_all_ = sieve::cli::model_catalogue(paths_of(known_models_), sieve::cli::training_run_dirs()); });
    chat_list_ = true;
    chat_list_row_ = 0;
}

void Hallway::chat_plug_in(const std::string& path)
{
    fs::path p = from_u8(path);
    std::error_code ec;
    if (const fs::path whole = fs::absolute(p, ec); !ec) p = whole.lexically_normal();
    if (!p.has_filename()) p = p.parent_path(); // (a folder given with a slash after it)
    const Catalogue m = sieve::cli::look_at_model(p);
    if (!m.usable())
    {
        chat_note(trf("chat.plug.failed", {m.name, m.trouble}), true);
        return;
    }
    // Loaded now rather than at the first word said, so that one Sieve cannot run says so here, and the
    // model used until now stays.
    const std::string was_text = text_model_path_, was_picture = picture_model_path_;
    const bool was_talking = talk_to_file_;
    set_model_files(u8(p), picture_model_path_);
    if (!load_file_model())
    {
        set_model_files(was_text, was_picture);
        talk_to_file_ = was_talking;
        return;
    }
    talk_to_file_ = true;
    if (m.kind == Catalogue::Kind::Chat)
    {
        bool have = false;
        for (const fs::path& k : paths_of(known_models_)) have = have || k == p;
        if (!have) known_models_ += (known_models_.empty() ? "" : "|") + u8(p);
    }
    chat_note(trf("chat.plug.done", {m.name, m.what}), true);
    if (chat_choice_) chat_choice_();
}

void Hallway::chat_list_use(size_t row)
{
    chat_list_ = false;
    if (row == 0) // the model in hand
    {
        talk_to_file_ = false;
        chat_note(tr("chat.speaking.hand"));
        return;
    }
    if (row > chat_models_all_.size()) // the last row: one from anywhere
    {
        open_folder_dialog(chat_folder_picked, this, window_, nullptr, false, this);
        return;
    }
    const Catalogue m = chat_models_all_[row - 1];
    if (!m.usable())
    {
        chat_note(trf("chat.plug.failed", {m.name, m.trouble}));
        return;
    }
    switch (m.kind)
    {
    case Catalogue::Kind::Chat:
    case Catalogue::Kind::Text: chat_plug_in(u8(m.path)); return;
    case Catalogue::Kind::Picture:
    case Catalogue::Kind::Melody:
        picture_model_path_ = u8(m.path);
        chat_find_models();
        chat_note(trf("chat.models.draws", {m.name}));
        break;
    case Catalogue::Kind::Voice:
    {
        VoiceChoice v = voice_choice();
        v.name = m.name == "lj-speech" ? std::string() : m.name;
        set_voice_choice(v);
        chat_note(trf("chat.models.speaks", {m.name}));
        break;
    }
    case Catalogue::Kind::Depth: chat_note(trf("chat.models.depth", {m.name})); return;
    }
    if (chat_choice_) chat_choice_();
}

void Hallway::draw_chat_list(float x, float top, float w, float bottom)
{
    const SDL_Color ink = ui_ink(theme()), white = ui_text(), grey = ui_quiet(), red{255, 110, 100, 255};
    const SDL_Color ground = ui_ground(theme());
    chat_list_rects_.clear();
    const SDL_FRect box{x, top, w, bottom - top};
    SDL_SetRenderDrawColor(r_, ground.r / 4, ground.g / 4, ground.b / 4, 255);
    ui_fill(r_, &box);
    SDL_SetRenderDrawColor(r_, ink.r, ink.g, ink.b, 255);
    ui_frame(r_, &box);
    text(x + 12, top + 10, fit(tr("chat.models.title"), w - 24, 2), 2, ink);
    text(x + 12, top + 32, fit(tr("chat.models.keys"), w - 24, 1), 1, grey);
    const size_t n = chat_models_all_.size() + 2;
    chat_list_row_ = std::clamp(chat_list_row_, 0, int(n) - 1);
    const size_t shown = size_t(std::max(1.0f, (box.h - 58) / kListRow));
    const size_t first = size_t(chat_list_row_) >= shown ? size_t(chat_list_row_) + 1 - shown : 0;
    const SDL_FPoint at = chat_pointer();
    auto same = [](const fs::path& a, const std::string& b) {
        std::error_code ec;
        return !b.empty() && (a == from_u8(b) || (fs::exists(a, ec) && fs::exists(from_u8(b), ec) && fs::equivalent(a, from_u8(b), ec)));
    };
    // Where there is more than shows, a word at that edge.
    if (first + shown < n) text(x + w - 12 - text_width(tr("chat.more"), 1), bottom - 14, tr("chat.more"), 1, ink);
    if (first) text(x + w - 12 - text_width(tr("chat.more.above"), 1), top + 32, tr("chat.more.above"), 1, ink);
    const std::string voice = voice_choice().name.empty() ? "lj-speech" : voice_choice().name;
    for (size_t i = first; i < std::min(n, first + shown); ++i)
    {
        const SDL_FRect r{x + 6, top + 50 + kListRow * float(i - first), w - 12, kListRow - 2};
        chat_list_rects_.push_back({r, i});
        if (SDL_PointInRectFloat(&at, &r) || int(i) == chat_list_row_)
        {
            SDL_SetRenderDrawColor(r_, ink.r, ink.g, ink.b, int(i) == chat_list_row_ ? 80 : 40);
            ui_fill(r_, &r);
        }
        if (i == 0 || i == n - 1)
        {
            text(r.x + 10, r.y + 6, tr(i ? "chat.menu.plug" : "chain.hand"), 1, white);
            text(r.x + 10, r.y + 20, fit(i ? tr("chat.models.plug.what") : trf("chat.models.hand.what", {short_address(talk_hex_)}), r.w - 20, 1), 1, grey);
            if (!i && !talking_to_file()) text(r.x + r.w - 10 - text_width(tr("chat.models.in_use"), 1), r.y + 6, tr("chat.models.in_use"), 1, ink);
            continue;
        }
        const Catalogue& m = chat_models_all_[i - 1];
        bool used = false;
        if (m.kind == Catalogue::Kind::Chat || m.kind == Catalogue::Kind::Text) used = talking_to_file() && same(m.path, text_model_path_);
        else if (m.kind == Catalogue::Kind::Picture || m.kind == Catalogue::Kind::Melody)
            used = !chat_models_.empty() && same(m.path, u8(chat_models_[size_t(std::clamp(chat_model_, 0, int(chat_models_.size()) - 1))]));
        else if (m.kind == Catalogue::Kind::Voice) used = m.name == voice;
        const std::string mark = used ? tr("chat.models.in_use") : std::string();
        text(r.x + 10, r.y + 6, fit(m.name + "  (" + kind_of(m) + ")", r.w - 30 - text_width(mark, 1), 1), 1, m.usable() ? white : grey);
        if (used) text(r.x + r.w - 10 - text_width(mark, 1), r.y + 6, mark, 1, ink);
        text(r.x + 10, r.y + 20, fit(m.usable() ? m.what : m.trouble, r.w - 20, 1), 1, m.usable() ? grey : red);
    }
}

} // namespace hallway::hall
