// The Media Player, from the pause menu: the background music's settings, the melodies it has
// played and the ones kept (music.hpp has the player itself).
//
// Three columns, as the filter designer has: on the left the last ten melodies the player chose,
// each with the mode it played in (MENUS or WORLD) and when; in the middle the controls; on the
// right the favourites. The controls show one mode's settings at a time (MODE at the top switches
// between MENUS, WORLD and PERSONAL, which have one form and three sets of values): the music on or off, its
// volume, where its melodies come from (the audio line, or tracks of the tracks line and how many
// units), their length, tempo, voice, echo and the quiet between them, a new melody now, and the
// mode's own stack of audio filters with their settings, apart from the setup menu's. Below them
// the actions, which act on the highlighted melody of whichever list was used last: play it, go to
// it (on the audio line, or the tracks line for a track, in hand; one this hallway does not have
// builds the hallway again with it), save it as MIDI, and add it to the favourites or take it off
// them.
//
// PERSONAL (IDEAS 19.220) is your personal dimension's music, kept in its world file rather than the
// player's settings: the dimension open, or the one last opened (worlds/personal.world beside the
// settings until one is). Until it is given music of its own (Music here, at the top) it plays WORLD's,
// and nothing more is shown; given its own, it starts as a copy of WORLD's in the mode of the line you
// are on, and has the same form less each line's mode, with the dimension's one mode in their place and
// a melody it can keep (the highlighted one, by "Keep it here") played every time in place of one drawn.
// Every change is written into the world file at once.
//
// Keys: Tab moves between the columns, Up and Down along one, Left and Right change a setting
// (Shift: ten steps), ENTER plays a melody or presses a button, G goes to the melody, F saves it,
// V adds it to the favourites (or takes it off, in that list), N plays a new melody now, Esc
// goes back to the pause menu. Those are their defaults: every one is on the key registry (IDEAS 19.199,
// keys.hpp's media_keys), so Settings > Controls > Keys can give it another, and the footer and the
// rows that name a key read it from there.

#include "hallway.hpp"

#include "dialogs.hpp"
#include "keys.hpp"
#include "personal_world.hpp"
#include "ui_style.hpp"

#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace hallway::hall {

namespace {

constexpr float kRowH = 18;

void SDLCALL media_save_chosen(void* user, const char* const* files, int)
{
    if (!files || !files[0]) return; // cancelled
    static_cast<Hallway*>(user)->media_saved(files[0]);
}

std::string mode_name(MusicMode m) { return tr(m == MusicMode::Menus ? "music.mode.menus" : m == MusicMode::Personal ? "music.mode.personal" : "music.mode.world"); }

// The dimension's world file as the Media Player names it: its folder's name and its own.
std::string world_name(const std::filesystem::path& w)
{
    if (w.empty()) return "";
    const std::u8string s = (w.parent_path().filename() / w.filename()).generic_u8string();
    return std::string(s.begin(), s.end());
}

std::string melody_line(const MusicMelody& t)
{
    return (t.when.empty() ? "--:--" : t.when) + "  " + t.where() + "  " + t.short_address(14) + "  " + t.notation();
}

} // namespace

void Hallway::open_media_player()
{
    media_open_ = true;
    media_area_ = 1;
    media_row_ = 0;
    media_top_ = 0;
    media_mode_ = MusicMode::World;
    {
        std::lock_guard<std::mutex> lock(media_mx_);
        media_status_ = music() ? music()->status() : tr("media.no_player");
    }
    media_had_mouse_ = SDL_GetWindowRelativeMouseMode(window_);
    SDL_SetWindowRelativeMouseMode(window_, false);
}

void Hallway::close_media_player()
{
    media_open_ = false;
    // (Going to a melody from it leaves it for the world: Esc is then the pause menu's again.)
    SDL_SetWindowRelativeMouseMode(window_, media_had_mouse_);
}

std::vector<Hallway::MediaRow> Hallway::media_rows() const
{
    using K = MediaRow::Kind;
    std::vector<MediaRow> rows;
    if (media_mode_ == MusicMode::Personal)
    {
        // A dimension without music of its own: only whether it has some, and the actions.
        rows.push_back({K::Mode, {}, {}, -1});
        rows.push_back({K::Own, {}, {}, -1});
        if (!music() || !music()->personal())
        {
            for (K k : {K::Play, K::GoTo, K::Save, K::Favourite}) rows.push_back({k, {}, {}, -1});
            return rows;
        }
    }
    for (K k : {K::Mode, K::On, K::Volume, K::Source, K::Units, K::Length, K::NoteSet, K::Low, K::High, K::Durations, K::Voices, K::Tempo, K::Voice, K::Echo, K::Gap})
        if (!(k == K::Mode && media_mode_ == MusicMode::Personal)) rows.push_back({k, {}, {}, -1});
    // WORLD's character: a mode for each line, and the key round the circle of fifths.
    if (media_mode_ == MusicMode::World)
    {
        rows.push_back({K::Character, {}, {}, -1});
        for (int li = 0; li < kLines; ++li) rows.push_back({K::LineMode, {}, {}, li}); // in door order
        rows.push_back({K::Fifths, {}, {}, -1});
    }
    // PERSONAL's: the dimension's one mode, and the melody it keeps.
    if (media_mode_ == MusicMode::Personal)
        for (K k : {K::DimMode, K::Kept}) rows.push_back({k, {}, {}, -1});
    for (K k : {K::Next, K::Filters}) rows.push_back({k, {}, {}, -1});
    if (MusicPlayer* p = music())
    {
        const MusicSettings s = p->settings(media_mode_);
        const sieve::NoteSet set = s.notes();
        // The filters judge a melody, or a track's units joined (N units long).
        sieve::FilterLine fl{"audio", set.id(), set.base(), s.length * set.voices * (s.tracks ? s.units : 1), nullptr, 0, 0, 0};
        for (const sieve::FilterSpec* f : sieve::filters_for(fl))
        {
            rows.push_back({K::Filter, f->name(), {}, -1});
            if (s.filters.is_enabled(f->name()))
                for (const auto& prm : f->params) rows.push_back({K::Param, f->name(), prm.key, -1});
        }
    }
    for (K k : {K::Play, K::GoTo, K::Save, K::Favourite}) rows.push_back({k, {}, {}, -1});
    if (media_mode_ == MusicMode::Personal) rows.push_back({K::Keep, {}, {}, -1});
    return rows;
}

void Hallway::media_write_personal()
{
    MusicPlayer* p = music();
    if (!p) return;
    const auto own = p->personal();
    const std::filesystem::path w = p->personal_world();
    const std::string err = PersonalWorld::write_music(w, own ? personal_music_line(*own) : std::string());
    std::lock_guard<std::mutex> lock(media_mx_);
    media_status_ = !err.empty() ? err : trf(own ? "media.personal.kept" : "media.personal.removed", {world_name(w)});
}

std::string Hallway::media_report() const
{
    MusicPlayer* p = music();
    if (!media_open_ || media_mode_ != MusicMode::Personal || !p) return "";
    const auto own = p->personal();
    std::string status;
    {
        std::lock_guard<std::mutex> lock(media_mx_);
        status = media_status_;
    }
    return "PERSONAL (" + world_name(p->personal_world()) + "): " + (own ? "its own: " + personal_music_summary(*own) : std::string("none of its own (WORLD's music)")) +
           (status.empty() ? "" : "; " + status);
}

std::optional<MusicMelody> Hallway::media_selected() const
{
    if (!music()) return std::nullopt;
    const auto list = media_list_ == 2 ? music()->favourites() : music()->recent();
    const int i = media_sel_[media_list_];
    if (i < 0 || i >= int(list.size())) return std::nullopt;
    return list[size_t(i)];
}

void Hallway::media_saved(const std::string& path)
{
    std::vector<uint32_t> notes;
    sieve::NoteSet set;
    {
        std::lock_guard<std::mutex> lock(media_mx_);
        notes = media_saving_;
        set = media_saving_set_;
    }
    std::string done;
    try
    {
        const uint32_t per = uint32_t(std::max<size_t>(1, notes.size() / std::max<uint32_t>(1, set.voices)));
        cli::save_unit(audio_line(set, per), notes, path, 16); // refuses what the vault holds
        done = trf("hand.saved", {path});
    }
    catch (const std::exception& e)
    {
        done = trf("hand.save_failed", {e.what()});
    }
    std::lock_guard<std::mutex> lock(media_mx_);
    media_status_ = done;
}

// Walk to a melody: the audio line at its slot, or for a track the tracks line at its, in hand.
// Only a hallway whose audio line is the melody's note set and length (and, for a track, whose
// tracks are as many units) has it; otherwise the application builds one that does.
void Hallway::go_to_melody(const MusicMelody& m)
{
    if (m.notes.empty()) return;
    const uint32_t units = std::max<uint32_t>(1, m.units);
    const Space& audio = unit_line(LineKind::Audio).space;
    const int tracks = line_of(Media::Tracks);
    const bool here = audio.symbols_id() == m.set.id() && uint64_t(audio.unit_length()) * units == m.notes.size() &&
                      (!m.units || (comps_[size_t(tracks)].space && comps_[size_t(tracks)].space->units() == m.units));
    if (!here)
    {
        melody_to_go_ = m;
        request_ = Request::GoToMelody;
        return;
    }
    if (media_open_) close_media_player();
    media_from_main_ = false; // in the world now: Esc is the pause menu's again
    if (pause_open_) close_pause();
    drop_in_hand();
    trail_.clear();
    door_back_.clear();
    set_line(m.units ? tracks : line_of(LineKind::Audio)); // by name: the doors have moved before
    go_to_unit(m.notes, true);
    message(trf(m.units ? "media.went.track" : "media.went", {std::to_string(m.notes.size())}));
}

void Hallway::media_act(MediaRow::Kind k, bool& quit)
{
    MusicPlayer* p = music();
    if (!p) return;
    using K = MediaRow::Kind;
    auto say = [&](const std::string& s) {
        std::lock_guard<std::mutex> lock(media_mx_);
        media_status_ = s;
    };
    if (k == K::Keep)
    {
        // The highlighted melody kept by the dimension, played every time in place of one drawn.
        auto own = p->personal();
        const auto t = media_selected();
        if (!own) say(tr("media.personal.own_first"));
        else if (!t) say(tr("media.nothing_selected"));
        else
        {
            own->melody_set = t->set.id();
            own->melody_units = t->units;
            own->melody = t->notes;
            p->set_settings(MusicMode::Personal, *own);
            p->next(MusicMode::Personal);
            media_write_personal();
        }
        return;
    }
    if (k == K::Next)
    {
        p->next(media_mode_);
        say(trf("media.next_done", {mode_name(media_mode_)}));
        return;
    }
    const auto t = media_selected();
    if (!t)
    {
        say(tr("media.nothing_selected"));
        return;
    }
    switch (k)
    {
    case K::Play:
        p->play(*t);
        say(trf("media.playing", {mode_name(t->mode)}));
        break;
    case K::GoTo:
        go_to_melody(*t);
        if (request_ == Request::GoToMelody) quit = true; // the application builds the hallway again
        break;
    case K::Save:
    {
        {
            std::lock_guard<std::mutex> lock(media_mx_);
            media_saving_ = t->notes;
            media_saving_set_ = t->set;
        }
        const char* docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
        // Named by twelve digits of its address: a track's last twelve, since it begins with zeros.
        const std::string addr = t->address();
        const std::string name = (t->units ? "sieve-tracks-" + addr.substr(addr.size() - std::min<size_t>(12, addr.size())) : "sieve-audio-" + addr.substr(0, 12)) + ".mid";
        const std::string start = docs ? std::string(docs) + name : name;
        save_file_dialog(media_save_chosen, this, window_, nullptr, 0, start.c_str(), this);
        break;
    }
    case K::Favourite:
        if (media_list_ == 2)
        {
            const std::string err = p->remove_favourite(size_t(media_sel_[2]));
            say(err.empty() ? tr("media.fav_removed") : err);
            media_sel_[2] = std::max(0, std::min(media_sel_[2], int(p->favourites().size()) - 1));
        }
        else
        {
            const std::string err = p->add_favourite(*t);
            const std::u8string where = p->favourites_path().u8string();
            say(err.empty() ? trf("media.fav_added", {std::string(where.begin(), where.end())}) : err);
        }
        break;
    default: break;
    }
}

// Left and Right on a control (and ENTER, as Right, on a switch or a button).
void Hallway::media_change(int dir, bool big, bool& quit)
{
    MusicPlayer* p = music();
    if (!p) return;
    const auto rows = media_rows();
    if (media_row_ < 0 || media_row_ >= int(rows.size())) return;
    const MediaRow& row = rows[size_t(media_row_)];
    using K = MediaRow::Kind;
    if (row.kind == K::Mode)
    {
        // MENUS, WORLD, PERSONAL and round again (Left the other way).
        media_mode_ = MusicMode(((int(media_mode_) + (dir < 0 ? -1 : 1)) % kMusicSpaces + kMusicSpaces) % kMusicSpaces);
        return;
    }
    if (row.kind == K::Own)
    {
        // Music of its own, starting from WORLD's as it sounds on this line, or none again (WORLD's).
        if (p->personal_world().empty())
        {
            std::lock_guard<std::mutex> lock(media_mx_);
            media_status_ = tr("pworld.music.no_world");
            return;
        }
        std::optional<MusicSettings> own;
        if (!p->personal())
        {
            own = p->settings(MusicMode::World);
            own->character = own->modes[size_t(kDimensions[li_].media)];
            own->melody.clear(), own->melody_set.clear(), own->melody_units = 0, own->unknown.clear();
        }
        p->set_personal(p->personal_world(), own);
        media_write_personal();
        return;
    }
    if (row.kind == K::Next || row.kind == K::Play || row.kind == K::GoTo || row.kind == K::Save || row.kind == K::Favourite || row.kind == K::Keep)
    {
        media_act(row.kind, quit);
        return;
    }
    MusicSettings s = p->settings(media_mode_);
    const int by = dir * (big ? 10 : 1);
    switch (row.kind)
    {
    case K::On: s.on = !s.on; break;
    case K::Volume: s.volume = std::clamp(s.volume + by * 5, 0, 100); break;
    case K::Source: s.tracks = !s.tracks; break;
    case K::Units:
        if (!s.tracks) return;
        s.units = uint32_t(std::clamp(int(s.units) + by, 1, 64));
        break;
    case K::Length: s.length = uint32_t(std::clamp(int(s.length) + by, 1, 4096)); break;
    case K::NoteSet: s.note_set = s.note_set == "notes2" ? "notes104" : "notes2"; break;
    case K::Low:
    case K::High:
    {
        // A semitone at a time (Shift: an octave), within C2..C7, at least an octave apart.
        if (s.note_set != "notes2") return;
        const int step = dir * (big ? 12 : 1);
        int lo = int(sieve::note_midi_of(s.low)), hi = int(sieve::note_midi_of(s.high));
        if (row.kind == K::Low) lo = std::clamp(lo + step, int(sieve::kNoteLowest), hi - 11);
        else hi = std::clamp(hi + step, lo + 11, int(sieve::kNoteHighest));
        s.low = sieve::note_name(uint32_t(lo));
        s.high = sieve::note_name(uint32_t(hi));
        break;
    }
    case K::Durations:
    {
        if (s.note_set != "notes2") return;
        static const std::vector<std::string> presets = {"seEqQhHw", "seqhw", "eEqQhHw", "eqhw", "qhw", "sq"};
        const auto it = std::find(presets.begin(), presets.end(), s.durations);
        const int n = int(presets.size()), i = it == presets.end() ? 0 : int(it - presets.begin());
        s.durations = presets[size_t(((i + dir) % n + n) % n)];
        break;
    }
    case K::Voices:
        if (s.note_set != "notes2") return;
        s.voices = uint32_t(std::clamp(int(s.voices) + dir, 1, int(sieve::kMaxVoices)));
        break;
    case K::Tempo: s.tempo = std::clamp(s.tempo + by * 2, 20, 300); break;
    case K::Voice: s.voice = Voice((int(s.voice) + dir + 4) % 4); break;
    case K::Echo: s.echo = std::clamp(s.echo + by * 5, 0, 80); break;
    case K::Gap: s.gap = std::clamp(s.gap + by, 0, 600); break;
    case K::Fifths: s.fifths = !s.fifths; break;
    case K::DimMode: s.character = ((s.character + 1 + dir) % (kMusicModes + 1) + kMusicModes + 1) % (kMusicModes + 1) - 1; break; // (none, then the seven)
    case K::Kept:
        if (s.melody.empty())
        {
            std::lock_guard<std::mutex> lock(media_mx_);
            media_status_ = tr("media.personal.keep_how");
            return;
        }
        s.melody.clear(), s.melody_set.clear(), s.melody_units = 0; // (drawn by the filters again)
        break;
    case K::LineMode:
    {
        int& mode = s.modes[size_t(kDimensions[row.line].media)];
        mode = ((mode + dir) % kMusicModes + kMusicModes) % kMusicModes;
        break;
    }
    case K::Filter: (void)cli::tick_filter_by_hand(s.filters, row.filter, !s.filters.is_enabled(row.filter)); break; // with its prerequisites
    case K::Param:
    {
        const sieve::FilterSpec* spec = sieve::find_filter(row.filter);
        if (!spec) return;
        const sieve::FilterParam* prm = nullptr;
        for (const auto& q : spec->params)
            if (q.key == row.key) prm = &q;
        if (!prm) return;
        sieve::FilterValues& vals = s.filters.values[row.filter];
        if (prm->kind == sieve::FilterParam::Kind::Integer)
        {
            int64_t v = 0;
            try { v = sieve::param_int(*spec, vals, prm->key); } catch (const std::exception&) { v = std::stoll(prm->default_value); }
            vals[prm->key] = std::to_string(std::clamp<int64_t>(v + dir * prm->step * (big ? 10 : 1), prm->min, prm->max));
        }
        else if (!prm->choices.empty())
        {
            const std::string cur = sieve::param_value(*spec, vals, prm->key);
            const auto it = std::find(prm->choices.begin(), prm->choices.end(), cur);
            const int n = int(prm->choices.size()), i = it == prm->choices.end() ? 0 : int(it - prm->choices.begin());
            vals[prm->key] = prm->choices[size_t(((i + dir) % n + n) % n)];
        }
        break;
    }
    default: return;
    }
    p->set_settings(media_mode_, s);
    if (media_mode_ == MusicMode::Personal) media_write_personal();
}

// ---- the rings (IDEAS 19.175)
void Hallway::rings_event(const SDL_Event& e)
{
    if (e.type == SDL_EVENT_MOUSE_WHEEL) rings_.zoom(e.wheel.y > 0 ? 1 : -1);
    if (e.type != SDL_EVENT_KEY_DOWN) return;
    // Its keys on the registry (Settings > Controls > Keys, "The Media Player: the rings"); a modifier
    // held changes nothing, as before.
    namespace mk = media_keys;
    const std::string k = Keys::get().which({mk::kRingsClose, mk::kRingsZoomIn, mk::kRingsZoomOut}, e);
    if (k == mk::kRingsClose) rings_open_ = false;
    else if (k == mk::kRingsZoomIn) rings_.zoom(1);
    else if (k == mk::kRingsZoomOut) rings_.zoom(-1);
}

void Hallway::draw_rings(float W, float H)
{
    // The notes sounding now (or those held for a picture), the light moving with the clock.
    const Uint64 now = SDL_GetTicksNS();
    const float dt = rings_tick_ ? std::min(0.1f, float(double(now - rings_tick_) / 1e9)) : 0.0f;
    rings_tick_ = now;
    std::vector<RingNote> notes = rings_held_;
    if (notes.empty())
        if (MusicPlayer* p = music())
            for (const auto& s : p->sounding()) notes.push_back({s.midi, s.level});
    rings_.step(dt, notes);
    rings_.draw(r_, W, H);
}

void Hallway::media_event(const SDL_Event& e, bool& quit)
{
    MusicPlayer* p = music();
    const int counts[3] = {p ? int(p->recent().size()) : 0, int(media_rows().size()), p ? int(p->favourites().size()) : 0};
    auto focus = [&](int area) {
        media_area_ = area;
        if (area != 1) media_list_ = area;
    };
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && (e.button.button == SDL_BUTTON_LEFT || e.button.button == SDL_BUTTON_RIGHT))
    {
        float x = e.button.x, y = e.button.y;
        SDL_RenderCoordinatesFromWindow(r_, x, y, &x, &y);
        for (const auto& [r, at] : media_rects_)
            if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h)
            {
                focus(at.first);
                if (at.first == 1)
                {
                    const bool again = media_row_ == at.second;
                    media_row_ = at.second;
                    // A second click on a control changes it (right-click the other way).
                    if (again) media_change(e.button.button == SDL_BUTTON_RIGHT ? -1 : 1, false, quit);
                }
                else media_sel_[at.first] = at.second;
                return;
            }
        return;
    }
    if (e.type != SDL_EVENT_KEY_DOWN) return;
    const bool shift = (e.key.mod & SDL_KMOD_SHIFT) != 0;
    int& row = media_area_ == 1 ? media_row_ : media_sel_[media_area_];
    const int n = counts[media_area_];
    using K = MediaRow::Kind;
    // Its keys on the registry (Settings > Controls > Keys, "The Media Player"): asked which one it is,
    // with Shift (ten steps, the column before) or another modifier held as well.
    namespace mk = media_keys;
    const std::string k = Keys::get().which({mk::kUp, mk::kDown, mk::kLess, mk::kMore, mk::kChoose, mk::kNextColumn, mk::kBack, mk::kRings, mk::kGoTo, mk::kSave,
                                             mk::kFavourite, mk::kNext, mk::kMelody},
                                            e);
    if (k == mk::kRings && !(e.key.mod & SDL_KMOD_CTRL))
    {
        // The rings: the music as a circle of notes (IDEAS 19.175).
        rings_open_ = true;
        rings_tick_ = 0;
        return;
    }
    if (k == mk::kBack)
    {
        // Back to the pause menu, or, opened from the main menu, back to that.
        close_media_player();
        if (media_from_main_)
        {
            media_from_main_ = false;
            request_ = Request::MainMenu;
            quit = true;
        }
    }
    else if (k == mk::kNextColumn) focus((media_area_ + (shift ? 2 : 1)) % 3);
    else if (k == mk::kUp) { if (n > 0) row = (row + n - 1) % n; }
    else if (k == mk::kDown) { if (n > 0) row = (row + 1) % n; }
    else if (k == mk::kLess) { if (media_area_ == 1) media_change(-1, shift, quit); }
    else if (k == mk::kMore) { if (media_area_ == 1) media_change(1, shift, quit); }
    else if (k == mk::kChoose)
    {
        if (media_area_ == 1) media_change(1, false, quit);
        else media_act(K::Play, quit);
    }
    else if (k == mk::kGoTo) media_act(K::GoTo, quit);
    else if (k == mk::kSave) media_act(K::Save, quit);
    else if (k == mk::kFavourite) media_act(K::Favourite, quit);
    else if (k == mk::kNext) media_act(K::Next, quit);
    else if (k == mk::kMelody)
    {
        // A melody filter made in the Filter Designer (IDEAS 19.19), which plays what it keeps as
        // it is tested; the application opens it over this hallway and comes back here.
        request_ = Request::Designer;
        designer_melody_ = true;
        quit = true;
    }
}

void Hallway::draw_media_player(float W, float H)
{
    const SDL_Color ink = ui_ink(theme()), grey = ui_quiet(), white = ui_text(), dim{90, 90, 90, 255};
    SDL_SetRenderDrawColor(r_, 0, 0, 0, 255);
    const SDL_FRect all{0, 0, W, H};
    SDL_RenderFillRect(r_, &all);
    text(20, 16, tr("media.title"), 3, ink);
    media_rects_.clear();
    MusicPlayer* p = music();
    if (!p)
    {
        text(20, 70, tr("media.no_player"), 1, grey);
        draw_footer(r_, "media", 20, H - 26, W - 40, trk("media.keys"), grey);
        return;
    }
    const float gap = 20, lw = (W - 4 * gap) * 0.3f, cw = (W - 4 * gap) * 0.4f, rw = lw;
    const float lx = gap, cx = lx + lw + gap, rx = cx + cw + gap, top = 64, bottom = H - 96;
    const int shown = std::max(1, int((bottom - top - 24) / kRowH));

    auto frame = [&](float x, float w, int area, const std::string& title) {
        const bool focused = media_area_ == area;
        SDL_SetRenderDrawColor(r_, focused ? ink.r : dim.r, focused ? ink.g : dim.g, focused ? ink.b : dim.b, 255);
        const SDL_FRect box{x, top, w, bottom - top};
        ui_frame(r_, &box);
        text(x + 8, top + 6, title, 1, focused ? ink : grey);
    };
    auto highlight = [&](float x, float y, float w, bool focused) {
        SDL_SetRenderDrawColor(r_, ink.r, ink.g, ink.b, Uint8(focused ? 70 : 30));
        const SDL_FRect hl{x + 2, y - 3, w - 4, kRowH};
        SDL_RenderFillRect(r_, &hl);
    };

    // The two lists.
    auto list = [&](float x, float w, int area, const std::vector<MusicMelody>& tracks, const std::string& title, const std::string& empty) {
        frame(x, w, area, title);
        if (tracks.empty()) text(x + 8, top + 28, fit(empty, w - 16, 1), 1, dim);
        int& sel = media_sel_[area];
        sel = std::clamp(sel, 0, std::max(0, int(tracks.size()) - 1));
        const int first = std::max(0, sel - shown + 1);
        for (int i = first; i < std::min(int(tracks.size()), first + shown); ++i)
        {
            const float y = top + 28 + float(i - first) * kRowH;
            const bool chosen = i == sel && media_list_ == area;
            if (i == sel) highlight(x, y, w, media_area_ == area);
            text(x + 8, y, fit(melody_line(tracks[size_t(i)]), w - 16, 1), 1, chosen ? white : ink);
            media_rects_.push_back({SDL_FRect{x, y - 3, w, kRowH}, {area, i}});
        }
    };
    list(lx, lw, 0, p->recent(), tr("media.recent"), tr("media.recent_empty"));
    list(rx, rw, 2, p->favourites(), tr("media.favourites"), trk("media.favourites_empty"));

    // The controls.
    frame(cx, cw, 1, trf("media.controls", {mode_name(media_mode_)}));
    const MusicSettings s = p->settings(media_mode_);
    const auto rows = media_rows();
    media_row_ = std::clamp(media_row_, 0, int(rows.size()) - 1);
    if (media_row_ < media_top_) media_top_ = media_row_;
    if (media_row_ >= media_top_ + shown) media_top_ = media_row_ - shown + 1;
    const bool from_favs = media_list_ == 2;
    for (int i = media_top_; i < std::min(int(rows.size()), media_top_ + shown); ++i)
    {
        const MediaRow& row = rows[size_t(i)];
        const float y = top + 28 + float(i - media_top_) * kRowH;
        using K = MediaRow::Kind;
        std::string label, value;
        bool header = false;
        switch (row.kind)
        {
        case K::Mode: label = tr("media.mode"); value = "< " + mode_name(media_mode_) + " >"; break;
        case K::On: label = tr("media.on"); value = tr(s.on ? "media.value.on" : "media.value.off"); break;
        case K::Volume: label = tr("media.volume"); value = std::to_string(s.volume) + "%"; break;
        case K::Source: label = tr("media.source"); value = tr(s.tracks ? "media.source.tracks" : "media.source.audio"); break;
        case K::Units: label = "   " + tr("media.units"); value = s.tracks ? std::to_string(s.units) : tr("media.tracks_only"); break;
        case K::Length:
            label = tr(s.tracks ? (s.notes().voices > 1 ? "media.length.unit_voice" : "media.length.unit") : s.notes().voices > 1 ? "media.length.per_voice" : "media.length");
            value = trf("media.value.notes", {std::to_string(s.length)});
            break;
        case K::NoteSet:
            label = tr("media.note_set");
            value = s.note_set == "notes2" ? trf("media.note_set.notes2", {std::to_string(s.notes().base())}) : tr("media.note_set.notes104");
            break;
        case K::Low: label = "   " + tr("media.low"); value = s.note_set == "notes2" ? s.low : tr("setup.notes2_only"); break;
        case K::High: label = "   " + tr("media.high"); value = s.note_set == "notes2" ? s.high : tr("setup.notes2_only"); break;
        case K::Durations: label = "   " + tr("media.durations"); value = s.note_set == "notes2" ? s.durations : tr("setup.notes2_only"); break;
        case K::Voices: label = "   " + tr("media.voices"); value = s.note_set == "notes2" ? std::to_string(s.voices) : tr("setup.notes2_only"); break;
        case K::Tempo: label = tr("media.tempo"); value = trf("media.value.bpm", {std::to_string(s.tempo)}); break;
        case K::Voice: label = tr("media.voice"); value = tr(std::string("media.voice.") + voice_id(s.voice)); break;
        case K::Echo: label = tr("media.echo"); value = std::to_string(s.echo) + "%"; break;
        case K::Gap: label = tr("media.gap"); value = trf("media.value.seconds", {std::to_string(s.gap)}); break;
        case K::Character:
            label = tr(s.filters.is_enabled("key-data-v2") || s.filters.is_enabled("key-v1") ? "media.character" : "media.character.no_key");
            header = true;
            break;
        case K::LineMode: label = "   " + tr(line_key(row.line)); value = tr(std::string("media.mode.") + music_mode_name(s.modes[size_t(kDimensions[row.line].media)])); break;
        case K::Fifths: label = tr("media.fifths"); value = tr(s.fifths ? "media.value.on" : "media.value.off"); break;
        case K::Next: label = trk("media.next"); break;
        case K::Filters: label = tr(s.tracks ? "media.filters.tracks" : "media.filters"); header = true; break;
        case K::Filter:
        {
            const sieve::FilterSpec* f = sieve::find_filter(row.filter);
            label = std::string(s.filters.is_enabled(row.filter) ? "[x] " : "[ ] ") + row.filter + (f && !f->title.empty() ? "  " + f->title : "");
            break;
        }
        case K::Param:
        {
            const sieve::FilterSpec* f = sieve::find_filter(row.filter);
            label = "      " + row.key;
            const auto it = s.filters.values.find(row.filter);
            const sieve::FilterValues none;
            if (f) value = sieve::param_value(*f, it == s.filters.values.end() ? none : it->second, row.key);
            break;
        }
        case K::Play: label = tr("media.play"); break;
        case K::GoTo: label = trk("media.goto"); break;
        case K::Save: label = trk("media.save"); break;
        case K::Favourite: label = trk(from_favs ? "media.fav_remove" : "media.fav_add"); break;
        case K::Own:
            label = tr("media.personal.own");
            value = p->personal() ? trf("media.personal.own.yes", {world_name(p->personal_world())}) : tr("media.personal.own.no");
            break;
        case K::DimMode:
            label = tr(s.filters.is_enabled("key-data-v2") || s.filters.is_enabled("key-v1") ? "media.personal.mode" : "media.personal.mode.no_key");
            value = s.character < 0 ? tr("media.personal.mode.none") : tr(std::string("media.mode.") + music_mode_name(s.character));
            break;
        case K::Kept:
            label = tr("media.personal.melody");
            value = s.melody.empty() ? tr("media.personal.melody.drawn") : trf("media.personal.melody.kept", {std::to_string(s.melody.size())});
            break;
        case K::Keep: label = tr("media.personal.keep"); break;
        }
        if (i == media_row_) highlight(cx, y, cw, media_area_ == 1);
        const SDL_Color c = header ? grey : i == media_row_ && media_area_ == 1 ? white : ink;
        text(cx + 8, y, fit(label, value.empty() ? cw - 16 : cw * 0.6f, 1), 1, c);
        if (!value.empty()) text(cx + cw - 8 - text_width(value, 1), y, value, 1, c);
        if (!header) media_rects_.push_back({SDL_FRect{cx, y - 3, cw, kRowH}, {1, i}});
    }

    // Underneath: what is playing in each mode, what the actions would act on, and how it went.
    float y = bottom + 10;
    // (PERSONAL's line only while it is shown: the screen as it was otherwise)
    std::vector<MusicMode> spaces{MusicMode::Menus, MusicMode::World};
    if (media_mode_ == MusicMode::Personal) spaces.push_back(MusicMode::Personal);
    for (MusicMode m : spaces)
    {
        const auto now = p->now_playing(m);
        const std::string on = now ? now->short_address(18) + "  " + now->notation() : tr("media.nothing_yet");
        text(20, y, fit(trf("media.now", {mode_name(m), on}), W - 40, 1), 1, m == (in_menu() ? MusicMode::Menus : MusicMode::World) ? ink : grey);
        y += 14;
    }
    if (const auto t = media_selected())
        text(20, y, fit(trf("media.selected", {tr(from_favs ? "media.favourites" : "media.recent"), t->short_address(26), std::to_string(t->notes.size())}), W - 40, 1), 1, grey);
    y += 14;
    std::string status;
    {
        std::lock_guard<std::mutex> lock(media_mx_);
        status = media_status_;
    }
    if (status.empty()) status = p->status();
    if (!p->audio()) status = tr("media.silent") + (status.empty() ? "" : ": " + status);
    if (!status.empty()) text(20, y, fit(status, W - 40, 1), 1, white);
    draw_footer(r_, "media", 20, H - 18, W - 40, trk("media.keys"), grey); // (the one footer, footer.hpp: wrapped, not cut)
}

} // namespace hallway::hall
