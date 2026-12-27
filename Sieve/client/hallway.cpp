// Sieve hallway -- the corridor itself: the lines and where you stand in them, the filters,
// finding and placing units, movement and doors, input, the frame, and the models (Wireframe off). The parts
// drawn over it live in files of their own (hallway.hpp says which).

#include "hallway.hpp"
#include "favourites.hpp"
#include "gpu_memory.hpp"
#include "keys.hpp"
#include "character_look.hpp"

#include "cli/image_io.hpp"
#include "sieve/paths.hpp"
#include "sieve/character_voxels.hpp"
#include "cli/vault.hpp"
#include "cli/vault_decode.hpp"
#include "cli/timings.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <future>
#include <string>
#include <thread>
#include <vector>

namespace hallway::hall {

namespace {

// `work` on `n` threads, this one among them, every one joined before it returns. Should a thread
// fail to start, those already started are joined before the failure is passed on (a std::thread
// destroyed while it can still be joined ends the program).
template <class Work> void work_on_threads(unsigned n, const Work& work)
{
    std::vector<std::thread> threads;
    try
    {
        threads.reserve(n);
        for (unsigned t = 1; t < n; ++t) threads.emplace_back(work);
    }
    catch (...)
    {
        for (auto& t : threads) t.join();
        throw;
    }
    work();
    for (auto& t : threads) t.join();
}

} // namespace

Hallway::Hallway(SDL_Window* window, SDL_Renderer* renderer, std::vector<Line> lines, const FilterConfig& filters, uint32_t book_pages,
        ModelShape shape)
: window_(window), r_(renderer), lines_(std::move(lines)), tile_geometry_(build_tile()), hall_geometry_(build_tile(true, false)), case_geometry_(build_tile(false, true)),
      bin_tile_{build_tile(true, true, -1), build_tile(true, true, 1)}, bin_hall_{build_tile(true, false, -1), build_tile(true, false, 1)},
      bin_case_{build_tile(false, true, -1), build_tile(false, true, 1)}, edge_geometry_{build_edge(1), build_edge(-1)},
      book_geometry_{build_books(false), build_books(true)}, locator_(window, renderer, locator_host())
{
    texture_px_ = gpu::max_texture_px(r_);
    filters_ = filters; // what COST's tailoring starts from, and changes
    // The books line: a cover from the image line, a title and book_pages pages from the pages line.
    // (A pages line of a range of lengths: the books' pages and the titles stay at its longest, list O4.)
    const Line text_fixed = fixed_length(unit_line(LineKind::Text));
    const Line& text = text_fixed;
    const Line& image = unit_line(LineKind::Image);
    books_ = std::make_unique<BookSpace>(image.space, text.space, book_pages);
    // The models line: V vertices and F triangles on a grid of C steps (SPECIFICATIONS §12).
    model_space_ = std::make_unique<ModelSpace>(shape.vertices, shape.faces, shape.coords, text.space.key());
    // Every line but books and binary carries a title, and audio and video a cover from the image
    // line (SPECIFICATIONS §11, "Titled lines"). A title is written in the pages line's alphabet.
    {
        const std::string key = text.space.key();
        std::optional<Space> title; // a title length of 0 is no title
        if (shape.title_length > 0)
            title = text.alphabet ? Space(*text.alphabet, shape.title_length, key)
                                  : Space(text.space.symbols_id(), text.space.base(), shape.title_length, key);
        for (LineKind k : kLineOrder)
        {
            const Space& content = unit_line(k).space;
            std::optional<Space> cover;
            if (k == LineKind::Audio || k == LineKind::Video) cover = image.space;
            titled_[size_t(line_of(k))] = std::make_unique<TitledSpace>(title, cover, content.size(), space_shape(content), key);
        }
        titled_[kModelsLine] = std::make_unique<TitledSpace>(
            title, std::nullopt, model_space_->size(),
            "models/V" + std::to_string(shape.vertices) + "/F" + std::to_string(shape.faces) + "/C" + std::to_string(shape.coords), key);
        // Tracks and movies: a cover, the same title as the titled lines and N units of their line
        // (composition-v1), filtered part by part, each unit on its own and the units joined.
        for (int li = 0; li < kLines; ++li)
        {
            if (!is_composition(li)) continue;
            const LineKind base = *kDimensions[li].composes;
            const bool tracks = kDimensions[li].media == Media::Tracks;
            const uint32_t n = std::max<uint32_t>(1, tracks ? shape.track_units : shape.movie_units);
            Composition& c = comps_[size_t(li)];
            c.space = std::make_unique<CompositionSpace>(kDimensions[li].id, image.space, title, unit_line(base).space, n);
            c.joined = joined_line(unit_line(base), n);
            c.strands = strands_of(unit_line(base));
            const CompositionFilters& cf = tracks ? filters.tracks : filters.movies;
            modes_[li] = cf.mode == FilterMode::Full ? FilterMode::Compact : cf.mode; // (their titles are kept in compact)
            try
            {
                std::optional<sieve::FilterLine> title_line;
                if (title)
                {
                    title_line = filter_line(text);
                    title_line->length = title->unit_length();
                }
                c.stacks = build_composition_stacks(image, title_line, unit_line(base), n, cf);
                c.sieve = std::make_unique<CompositionSieve>(*c.space, c.stacks.cover, c.stacks.title, c.stacks.units, &c.stacks.joined, c.strands);
            }
            catch (const std::exception& e)
            {
                std::cerr << "filters for the " << kDimensions[li].id << " line: " << e.what() << "\n";
                c.sieve.reset();
                modes_[li] = FilterMode::Off;
            }
        }
        // Worlds: a cover, the same title as the titled lines and N models, each placed in a cell of
        // the grid with one of 24 turns (worldspace-v1), filtered part by part.
        world_space_ = std::make_unique<WorldSpace>(image.space, title, *model_space_, std::max<uint32_t>(1, shape.world_models),
                                                    std::clamp<uint32_t>(shape.world_grid, 1, 1024));
        modes_[kWorldsLine] = filters.worlds.mode == FilterMode::Full ? FilterMode::Compact : filters.worlds.mode; // (their titles are kept in compact)
        try
        {
            std::optional<sieve::FilterLine> title_line;
            if (title)
            {
                title_line = filter_line(text);
                title_line->length = title->unit_length();
            }
            world_stacks_ = build_world_stacks(image, title_line, *model_space_, filters.worlds);
            world_sieve_ = std::make_unique<WorldSieve>(*world_space_, world_stacks_.cover, world_stacks_.title, world_stacks_.models);
        }
        catch (const std::exception& e)
        {
            std::cerr << "filters for the worlds line: " << e.what() << "\n";
            world_sieve_.reset();
            modes_[kWorldsLine] = FilterMode::Off;
        }
        // AI: every language model of one shape (aispace-v1), judged by its weights ([ai]); its byte
        // tokenizer is the same for every shape.
        // The listed lines (dimensions.hpp `listed`): each its shelf, and its filters judging what the
        // shelf says they judge of an item ([fractals]: in compact, the shelf numbers the structural four's survivors
        // itself, list F, F-B, and the line hides what the rest, and those four on v4 to v6, set aside).
        for (int li = 0; li < kLines; ++li)
            if (is_listed(li))
            {
                // (in compact, the fractals' shelf numbers the survivors of the structural four ticked: list F, F-B)
                ListedOptions lo = shape.listed;
                const FilterMode fm = filters.fractals.mode;
                if (kDimensions[li].media == Media::Fractals && (fm == FilterMode::Compact || fm == FilterMode::Full))
                {
                    lo.fractal_compact.draws = filters.fractals.is_enabled("fractal-draws-v1");
                    lo.fractal_compact.grows = filters.fractals.is_enabled("fractal-grows-v1");
                    lo.fractal_compact.no_idle = filters.fractals.is_enabled("fractal-no-idle-v1");
                    lo.fractal_compact.canonical = filters.fractals.is_enabled("fractal-canonical-v1");
                }
                listed_[size_t(li)] = make_listed_shelf(kDimensions[li].media, lo);
                modes_[li] = FilterMode::Off;
                if (!listed_[size_t(li)]) continue;
                if (!listed_[size_t(li)]->trouble().empty()) std::cerr << kDimensions[li].id << ": " << listed_[size_t(li)]->trouble() << "\n";
                if (kDimensions[li].media != Media::Fractals) continue;
                try
                {
                    stacks_[li] = build_stack(listed_[size_t(li)]->filter_line(), filters.fractals);
                    const FilterMode m = filters.fractals.mode;
                    modes_[li] = m == FilterMode::Compact || m == FilterMode::Full ? FilterMode::Hide : m;
                }
                catch (const std::exception& e)
                {
                    std::cerr << "filters for the " << kDimensions[li].id << " line: " << e.what() << "\n";
                    stacks_[li] = FilterStack();
                }
            }
        ai_space_ = std::make_unique<AiSpace>(AiShape{shape.ai_layers, shape.ai_width, shape.ai_heads, shape.ai_bits}, key);
        ai_tokenizer_ = std::make_unique<sieve::llm::Tokenizer>(sieve::json::parse(AiSpace::tokenizer_json()));
        ai_filters_ = filters.ai;
        modes_[kAiLine] = filters.ai.mode == FilterMode::Full ? FilterMode::Compact : filters.ai.mode; // (full: no titles to keep)
        rebuild_ai_sieve();
        // The music's tracks are this hallway's: their addresses take its cover and title shapes.
        set_track_shape(image.space, title);
        // The binary line: every file up to binary_bytes, titled, with a cover as audio and video have.
        binary_space_ = std::make_unique<BinarySpace>(std::max<uint64_t>(1, shape.binary_bytes), key);
        // (No cover: a file's kind is read from its own first bytes instead, and shown on its front.)
        titled_[kBinaryLine] = std::make_unique<TitledSpace>(title, std::nullopt, binary_space_->size(), binary_space_->shape(), key);
    }
    // The binary line's filters: by the files' own kinds (binary-kind-v1).
    binary_filters_ = filters.binary;
    modes_[kBinaryLine] = filters.binary.mode == FilterMode::Full ? FilterMode::Compact : filters.binary.mode; // (full: not yet)
    rebuild_binary_sieve();
    // The models line's filters (not-a-file-v1), on a model's own number.
    model_filters_ = filters.models;
    modes_[kModelsLine] = filters.models.mode == FilterMode::Full ? FilterMode::Compact : filters.models.mode; // (full: not yet)
    rebuild_model_sieve();
    // Each line's filter stack and mode (sieve-filters.ini, edited in the setup menu).
    // (filters.lines[] is by kind, text image audio video, and the arrays here by door.)
    for (LineKind k : kLineOrder)
    {
        const int i = line_of(k);
        const LineFilters& lf = filters.lines[size_t(k)];
        const bool full = lf.mode == FilterMode::Full;
        modes_[i] = full ? FilterMode::Compact : lf.mode;
        try
        {
            stacks_[i] = build_stack(unit_line(k), lf);
        }
        catch (const std::exception& e)
        {
            std::cerr << "filters for the " << to_string(k) << " line: " << e.what() << "\n";
            modes_[i] = FilterMode::Off;
            continue;
        }
        try
        {
            // Compact needs the survivors in every ordering; if that fails, the line hides instead.
            // Only a line shown compact asks for them: working them out can take a while.
            const Ranker* rk = modes_[i] == FilterMode::Compact ? stacks_[i].ranker() : nullptr;
            if (rk && !rk->count().is_zero())
            {
                const Line& ln = unit_line(k);
                compact_[i] = std::make_unique<CompactLine>(*rk, ln.space.key(), stacks_[i].id(),
                                                            ln.guided ? ln.guided->model_ptr() : nullptr);
                // Full: the titled space over the survivors, its content each survivor's number in
                // positional order, its id naming the stack the survivors are of.
                if (full && titled_[size_t(i)])
                {
                    const TitledSpace& t = *titled_[size_t(i)];
                    full_[size_t(i)] = std::make_unique<TitledSpace>(t.title_space(), t.cover_space(), rk->count(),
                                                                     space_shape(ln.space) + "/survivors=" + stacks_[i].id(),
                                                                     ln.space.key());
                }
            }
        }
        catch (const std::exception& e)
        {
            std::cerr << "compact for the " << to_string(k) << " line: " << e.what() << " (hiding instead)\n";
        }
    }
    // The books line: a stack per part (cover, title, and all pages as one text), one mode.
    modes_[kBooksLine] = filters.books.mode == FilterMode::Full ? FilterMode::Compact : filters.books.mode; // (titles kept in compact)
    try
    {
        book_stacks_ = build_book_stacks(image, text, book_pages, filters.books);
        book_sieve_ = std::make_unique<BookSieve>(*books_, book_stacks_.cover, book_stacks_.title, book_stacks_.pages);
    }
    catch (const std::exception& e)
    {
        std::cerr << "filters for the books line: " << e.what() << "\n";
        book_sieve_.reset();
        modes_[kBooksLine] = FilterMode::Off;
    }
    // Bounds of one tile's geometry (plus its doors), for skipping tiles out of view.
    tile_lo_ = {-kHalfWidth, 0, -0.5f};
    tile_hi_ = {kHalfWidth, kHeight, kTile};
    for (const Segment& g : tile_geometry_)
        for (const Vec3& v : {g.a, g.b})
        {
            tile_lo_ = {std::min(tile_lo_.x, v.x), std::min(tile_lo_.y, v.y), std::min(tile_lo_.z, v.z)};
            tile_hi_ = {std::max(tile_hi_.x, v.x), std::max(tile_hi_.y, v.y), std::max(tile_hi_.z, v.z)};
        }
    rebase();
}

// The current line's medium, and whether its books vary in size: pages, pictures and books do;
// records (audio) and tapes (video) are all one size, as the real things are (world.hpp).
Media Hallway::media() const
{
    return kDimensions[li_].media;
}

// The guided line in use: in compact mode, the one restricted to survivors.
const GuidedLine& Hallway::guided() const
{
    return effective_mode() == FilterMode::Compact ? *compact_[li_]->guided() : *line().guided;
}

bool Hallway::guided_at(int i) const
{
    if (!guided_ || !line_at(i).guided) return false;
    return effective_mode(i) != FilterMode::Compact || !compact_[size_t(i)] || compact_[size_t(i)]->guided() != nullptr;
}

void Hallway::set_line(int li)
{
    li_ = li;
    rebase();
    music_line();
}

void Hallway::music_line()
{
    music_colours(theme().bg, theme().edge);
    if (music()) music()->set_line(li_);
}

void Hallway::set_mode(AddressMode m)
{
    mode_ = m;
    rebase();
}

void Hallway::enable_guided()
{
    guided_ = true;
    rebase();
}

// Moves along the corridor by whole tiles (walking, jumping). Only the line you are on: every
// other line keeps where you last stood on it (the minimap's dots), and a door takes you to the
// same angle on the next (cross).
void Hallway::move_tiles(int64_t d)
{
    sieve::cli::timings::Scope timed("hallway.move"); // into the next room: the kept items and pictures shifted
    if (d == 0) return;
    tile_ += d;
    face_shift_ += d; // a crate's place stays the same number while its key moves
    loop_tile_ = offset_loop_tile(d);
    all_loop_tiles_[li_] = loop_tile_;
    door_back_.clear(); // moved: the way back is by angle again
    // Keep the books already worked out that are still near enough to be drawn: they are the
    // same books, d tiles closer. (Books left behind are dropped, so the cache stays small.)
    std::unordered_map<int64_t, Book> shifted;
    if (d > -16 && d < 16)
    {
        const int64_t by = d * int64_t(sieve::books_per_tile());
        const int64_t lo = -int64_t(view_rooms()) * int64_t(sieve::books_per_tile()), hi = int64_t(view_rooms() + 1) * int64_t(sieve::books_per_tile());
        for (auto& [key, b] : cache_)
            if (key - by >= lo && key - by < hi) shifted.emplace(key - by, std::move(b));
        // The rendered crate faces move with them: the same models, d tiles closer.
        std::unordered_map<int64_t, Face> moved;
        for (auto& [key, cf] : faces_)
        {
            if (key - by >= lo && key - by < hi) moved.emplace(key - by, cf);
            else if (cf.tex) gpu::destroy(cf.tex);
        }
        faces_ = std::move(moved);
    }
    else clear_faces(); // too far to be the same shelves: start the field again
    cache_ = std::move(shifted);
    ++room_gen_; // the room you stand in is another one now
    // The vault's checks still out for the items kept are now for an old room and will be thrown
    // away, so they are asked again under their new places; otherwise those items would stay
    // withheld (dim, with no picture) until the cache is next cleared.
    for (auto& [key, b] : cache_)
    {
        if (!b.vault_pending) continue;
        try
        {
            vault_queue(key, vault_check(b));
        }
        catch (const std::exception&)
        {
            b.withheld = true; // failed closed, as everywhere in the vault
            b.vault_pending = false;
        }
    }
    refresh_labels();
}

// ---- filters
//
// Each line has a stack and a mode: off, mark (failing books dimmed), hide (failing books
// left out, every address where it was), excluded (the other way round: passing books left out,
// so what the stack sets aside can be walked and checked) or compact (only survivors, closed up, in every
// ordering: positional by survivor number, scrambled by a keyed shuffle of those numbers,
// guided on the guided line restricted to survivors). Compact needs a stack that can rank its
// survivors; otherwise the line hides instead.
FilterMode Hallway::effective_mode(int i) const
{
    if (i == kAiLine)
    {
        if (!ai_stack_ || ai_stack_->empty()) return FilterMode::Off;
        if (modes_[i] != FilterMode::Compact) return modes_[i];
        return ai_compact_ && !ai_compact_->count().is_zero() ? FilterMode::Compact : FilterMode::Hide;
    }
    if (i == kBinaryLine)
    {
        if (!binary_sieve_ || binary_sieve_->empty()) return FilterMode::Off;
        if (modes_[i] != FilterMode::Compact) return modes_[i];
        return binary_sieve_->can_rank() && !binary_sieve_->count().is_zero() ? FilterMode::Compact : FilterMode::Hide;
    }
    if (i == kModelsLine)
    {
        if (!model_sieve_ || model_sieve_->empty()) return FilterMode::Off;
        if (modes_[i] != FilterMode::Compact) return modes_[i];
        return model_sieve_->can_rank() && !model_sieve_->count().is_zero() ? FilterMode::Compact : FilterMode::Hide;
    }
    if (i == kBooksLine)
    {
        if (!book_sieve_ || book_sieve_->empty()) return FilterMode::Off;
        if (modes_[i] != FilterMode::Compact) return modes_[i];
        return books_compact() ? FilterMode::Compact : FilterMode::Hide;
    }
    if (i == kWorldsLine)
    {
        const WorldSieve* ws = world_sieve_.get();
        if (!ws || ws->empty()) return FilterMode::Off;
        if (modes_[i] != FilterMode::Compact) return modes_[i];
        return ws->can_rank() && !ws->count().is_zero() ? FilterMode::Compact : FilterMode::Hide;
    }
    if (is_composition(i))
    {
        const CompositionSieve* cs = comps_[size_t(i)].sieve.get();
        if (!cs || cs->empty()) return FilterMode::Off;
        if (modes_[i] != FilterMode::Compact) return modes_[i];
        return cs->can_rank() && !cs->count().is_zero() ? FilterMode::Compact : FilterMode::Hide;
    }
    const FilterStack& st = stacks_[i];
    if (st.empty()) return FilterMode::Off;
    const FilterMode m = modes_[i];
    if (m != FilterMode::Compact) return m;
    return compact_[i] ? FilterMode::Compact : FilterMode::Hide;
}

// The models line's own stack judges a model by its number (sieve/modelsieve.hpp).
bool Hallway::has_filters() const
{
    if (on_models()) return model_sieve_ && !model_sieve_->empty();
    if (on_binary()) return binary_sieve_ && !binary_sieve_->empty();
    if (on_composition()) return comp().sieve && !comp().sieve->empty();
    if (on_worlds()) return world_sieve_ && !world_sieve_->empty();
    if (on_ai()) return ai_stack_ && !ai_stack_->empty();
    return on_books() ? book_sieve_ && !book_sieve_->empty() : !stack().empty();
}

std::string Hallway::space_id() const
{
    return on_books()         ? books_->id()
           : on_composition() ? comp().space->id()
           : on_worlds()      ? world_space_->id()
           : on_ai()          ? ai_space_->id()
           : on_listed()      ? listed_shelf().id()
           : titled_here()    ? titled_here()->id()
                              : line().space.id();
}

std::string Hallway::compute_filter_status() const
{
    if (on_ai())
    {
        if (!has_filters()) return tr("hud.filters.none");
        const FilterMode m = effective_mode();
        std::string st = trf("hud.filters", {std::to_string(ai_stack_->size()), tr(std::string("mode.") + to_string(m))});
        // The language its models are judged to speak, and the model its layers are round.
        for (const auto& [name, key] : {std::pair<const char*, const char*>{"language-v1", "hud.ai.speaks"}, {"near-model-v1", "hud.ai.near"}})
            if (ai_filters_.is_enabled(name))
            {
                const FilterValues& v = ai_filters_.values_of(name);
                st += trf(key, {param_value(*find_filter(name), v, "run"), name == std::string("near-model-v1") ? param_value(*find_filter(name), v, "changes") : ""});
            }
        if (m == FilterMode::Compact) st += trf("hud.filters.units", {short_big(ai_compact_->count())});
        else if (m == FilterMode::Excluded && ai_compact_)
            st += trf("hud.filters.excluded", {short_big(BigUint(ai_space_->size()) -= ai_compact_->count())});
        else if (modes_[li_] == FilterMode::Compact)
            st += ai_compact_ ? tr("hud.filters.no_unit") : trf("hud.filters.blocked", {ai_stack_->compact_blocker()});
        return st;
    }
    if (on_books())
    {
        if (!has_filters()) return tr("hud.filters.none");
        const FilterMode m = effective_mode();
        const auto parts = std::to_string(book_stacks_.cover.size()) + "+" + std::to_string(book_stacks_.title.size()) + "+" +
                           std::to_string(book_stacks_.pages.size());
        std::string s = trf("hud.filters", {parts, tr(std::string("mode.") + to_string(m))});
        if (m == FilterMode::Compact) s += trf("hud.filters.books", {short_big(book_sieve_->count())});
        else if (m == FilterMode::Excluded && book_sieve_->can_rank())
            s += trf("hud.filters.excluded", {short_big(BigUint(books_->size()) -= book_sieve_->count())});
        else if (modes_[li_] == FilterMode::Compact)
            s += book_sieve_->can_rank() ? tr("hud.filters.no_book") : trf("hud.filters.blocked", {book_sieve_->blocker()});
        return s;
    }
    if (on_composition())
    {
        if (!has_filters()) return tr("hud.filters.none");
        const FilterMode m = effective_mode();
        const CompositionStacks& st = comp().stacks;
        const CompositionSieve& cs = *comp().sieve;
        const auto parts = std::to_string(st.cover.size()) + "+" + std::to_string(st.title.size()) + "+" + std::to_string(st.units.size()) + "+" +
                           std::to_string(st.joined.size());
        std::string s = trf("hud.filters", {parts, tr(std::string("mode.") + to_string(m))});
        if (m == FilterMode::Compact) s += trf("hud.filters.units", {short_big(cs.count())});
        else if (m == FilterMode::Excluded && cs.can_rank())
            s += trf("hud.filters.excluded", {short_big(BigUint(comp().space->size()) -= cs.count())});
        else if (modes_[li_] == FilterMode::Compact)
            s += cs.can_rank() ? tr("hud.filters.no_unit") : trf("hud.filters.blocked", {cs.blocker()});
        return s;
    }
    if (on_worlds())
    {
        if (!has_filters()) return tr("hud.filters.none");
        const FilterMode m = effective_mode();
        const WorldSieve& ws = *world_sieve_;
        const auto parts = std::to_string(world_stacks_.cover.size()) + "+" + std::to_string(world_stacks_.title.size()) + "+" +
                           std::to_string(world_stacks_.models.size());
        std::string s = trf("hud.filters", {parts, tr(std::string("mode.") + to_string(m))});
        if (m == FilterMode::Compact) s += trf("hud.filters.units", {short_big(ws.count())});
        else if (m == FilterMode::Excluded && ws.can_rank())
            s += trf("hud.filters.excluded", {short_big(BigUint(world_space_->size()) -= ws.count())});
        else if (modes_[li_] == FilterMode::Compact)
            s += ws.can_rank() ? tr("hud.filters.no_unit") : trf("hud.filters.blocked", {ws.blocker()});
        return s;
    }
    if (on_models())
    {
        if (!has_filters()) return tr("hud.filters.none");
        const FilterMode m = effective_mode();
        std::string st = trf("hud.filters", {std::to_string(model_sieve_->size()), tr(std::string("mode.") + to_string(m))});
        if (m == FilterMode::Compact) st += trf("hud.filters.units", {short_big(model_sieve_->count())});
        else if (m == FilterMode::Excluded && model_sieve_->can_rank())
            st += trf("hud.filters.excluded", {short_big(BigUint(model_space_->size()) -= model_sieve_->count())});
        else if (modes_[li_] == FilterMode::Compact)
            st += model_sieve_->can_rank() ? tr("hud.filters.no_unit") : trf("hud.filters.blocked", {model_sieve_->blocker()});
        return st;
    }
    if (on_binary())
    {
        if (!has_filters()) return tr("hud.filters.none");
        const FilterMode m = effective_mode();
        std::string st = trf("hud.filters", {std::to_string(binary_sieve_->size()), tr(std::string("mode.") + to_string(m))});
        if (m == FilterMode::Compact) st += trf("hud.filters.units", {short_big(binary_sieve_->count())});
        else if (m == FilterMode::Excluded)
            st += trf("hud.filters.excluded", {short_big(BigUint(binary_space_->size()) -= binary_sieve_->count())});
        else if (modes_[li_] == FilterMode::Compact)
            st += binary_sieve_->can_rank() ? tr("hud.filters.no_unit") : trf("hud.filters.blocked", {binary_sieve_->blocker()});
        return st;
    }
    const FilterStack& st = stack();
    if (st.empty()) return tr("hud.filters.none");
    const FilterMode m = effective_mode();
    // (the fractals' shelf in compact: its survivors numbered, those it cannot count judged and hidden; list F, F-B)
    if (on_listed() && listed_shelf().compact())
        return trf("hud.filters", {std::to_string(st.size()), tr("mode.compact")}) + trf("hud.filters.units", {short_big(listed_shelf().size())});
    std::string s = trf("hud.filters", {std::to_string(st.size()), tr(std::string("mode.") + to_string(full_here(li_) ? FilterMode::Full : m))});
    if (m == FilterMode::Compact) s += trf("hud.filters.units", {short_big(st.ranker()->count())});
    else if (m == FilterMode::Excluded && st.ranker())
        s += trf("hud.filters.excluded", {short_big(BigUint(line().space.size()) -= st.ranker()->count())});
    else if (modes_[li_] == FilterMode::Compact)
        s += st.ranker() ? tr("hud.filters.no_unit") : trf("hud.filters.blocked", {st.compact_blocker()});
    return s;
}

// How many units line i has in its loop, in the current ordering and filter mode.
BigUint Hallway::units_of(int i) const
{
    // Binary's files stand on one wall, so its loop counts twice as many slots, the right wall's
    // empty (loop_pos()).
    if (i == kBinaryLine)
    {
        // Compact: only the surviving files, closed up (their titles blank, as a compact line's are).
        BigUint m = effective_mode(i) == FilterMode::Compact ? binary_sieve_->count() : titled_[kBinaryLine]->size();
        m -= BigUint(1);
        return loop_pos(m) += BigUint(1);
    }
    // Compact: only the surviving models, closed up (their titles blank, as a compact line's are).
    if (i == kModelsLine) return effective_mode(i) == FilterMode::Compact ? model_sieve_->count() : titled_[kModelsLine]->size();
    if (i == kBooksLine) return effective_mode(i) == FilterMode::Compact ? book_sieve_->count() : books_->size();
    if (is_composition(i))
        return effective_mode(i) == FilterMode::Compact ? comps_[size_t(i)].sieve->count() : comps_[size_t(i)].space->size();
    if (i == kWorldsLine) return effective_mode(i) == FilterMode::Compact ? world_sieve_->count() : world_space_->size();
    if (i == kAiLine) return effective_mode(i) == FilterMode::Compact ? ai_compact_->count() : ai_space_->size();
    if (is_listed(i)) return listed_[size_t(i)] ? listed_[size_t(i)]->size() : BigUint();
    if (guided_at(i)) return BigUint::pow(2, zoom_);
    if (effective_mode(i) == FilterMode::Compact) return full_here(i) ? full_[size_t(i)]->size() : compact_[i]->count();
    return titled_[size_t(i)] ? titled_[size_t(i)]->size() : line_at(i).space.size();
}

// The loop of the current line in the current ordering, and which of its tiles you are in.
// A full modulo is only needed when the line, ordering or zoom changes.
// The readout's tile and loop labels, worked out when they change rather than every frame.
// The compass's dots go with them: each one is a big-integer division of where you stand by
// how long the line is, and they only move when you do, so doing them here keeps them out of
// the draw path, where they would otherwise be repeated for all seven lines sixty times a
// second for an answer that had not changed.
void Hallway::refresh_labels()
{
    tile_label_ = short_big(tile_.magnitude, tile_.negative);
    loop_label_ = short_big(loop_.tiles());
    for (int i = 0; i < kLines; ++i) line_fraction_[i] = compute_line_fraction(i);
    // The compass's bearing, exactly, from the first unit of the tile you stand in (where its
    // needle points), to Angle Precision's places.
    BigUint first = all_loop_tiles_[size_t(li_)];
    first <<= sieve::books_per_tile_bits();
    const BigUint units = units_of(li_);
    if (first >= units) first = BigUint();
    bearing_text_ = exact_degrees(first, units, angle_decimals_);
}

void Hallway::rebase()
{
    // The guided zoom can never be finer than the line's own precision (16 bits per character).
    if (unit_line(LineKind::Text).guided) zoom_ = std::clamp<uint32_t>(zoom_, 1, uint32_t(std::min<size_t>(unit_line(LineKind::Text).guided->scale_bits(), UINT32_MAX)));
    loop_ = LineLoop(units_of(li_));
    loop_tile_ = loop_.loop_tile(tile_);
    // Every line's loop too, and where you last stood on each: the line you are on is where you
    // are; the others keep their place (0 until you have been there), brought inside their loop
    // if a change of ordering or zoom has made it shorter.
    for (int i = 0; i < kLines; ++i)
    {
        all_loops_[i] = LineLoop(units_of(i));
        if (i == li_) all_loop_tiles_[i] = loop_tile_;
        else if (all_loop_tiles_[i] >= all_loops_[i].tiles()) all_loop_tiles_[i] = BigUint::mod(all_loop_tiles_[i], all_loops_[i].tiles());
    }
    cache_.clear();
    ++room_gen_;
    clear_faces();
    filter_status_ = compute_filter_status();
    refresh_labels();
}

// The first bytes of the file at a positional binary-v1 address, and its length, without
// converting the whole file. The file of L bytes is v - 0101...01 (L ones), so its first n bytes
// are the top of that difference: the top of v less n ones, less one more if the part of v below
// them is smaller than the ones below them (a borrow).
static std::vector<uint8_t> file_head(const BigUint& v, size_t most, uint64_t& size)
{
    // 0101...01 of n bytes, (256^n - 1) / 255: by a shift and one small division rather than by
    // reading a hex string of 2n digits, and the last one kept, since a room of files has the same
    // length (on a line of 5 MB files, building the string was most of an item's 40 ms).
    auto ones = [](size_t n) {
        thread_local size_t last_n = 0;
        thread_local BigUint last;
        if (n == 0) return BigUint();
        if (n != last_n)
        {
            BigUint t(1);
            t <<= 8 * n;
            t -= BigUint(1);
            t.divmod_small(255);
            last = std::move(t);
            last_n = n;
        }
        return last;
    };
    BigUint t = v;
    t.mul_small(255);
    t.add_small(1);
    const size_t length = (t.bit_length() - 1) / 8;
    size = length;
    if (length == 0) return {};
    const size_t n = std::min(most, length), shift = 8 * (length - n);
    BigUint top = v;
    top >>= shift;
    BigUint below = top;
    below <<= shift;
    BigUint low = v;
    low -= below;
    BigUint head = top;
    head -= ones(n);
    if (low < ones(length - n)) head -= BigUint(1);
    const std::string h = head.to_hex(2 * n);
    std::vector<uint8_t> out(n);
    auto nib = [](char c) { return uint8_t(c <= '9' ? c - '0' : c - 'a' + 10); };
    for (size_t i = 0; i < n; ++i) out[i] = uint8_t(nib(h[2 * i]) << 4 | nib(h[2 * i + 1]));
    return out;
}


const Hallway::Book& Hallway::book(int64_t dt, uint32_t slot)
{
    const int64_t key = dt * int64_t(sieve::books_per_tile()) + slot;
    auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;
    // Thin: only your own room's books are worked out and kept, so a line of huge units keeps a
    // room of them; the rooms either side stand bare. (Working them out and dropping them again,
    // as this once did, rebuilt both neighbours on every frame: tens of seconds a room of files of
    // megabytes, with the window not answering.)
    if (thin() && dt != 0)
    {
        static const Book bare = [] {
            Book e;
            e.empty = true;
            return e;
        }();
        return bare;
    }
    sieve::cli::timings::Scope timed("hallway.item"); // one item worked out: content, filters, vault
    if (cache_.size() > cached_units())
    {
        cache_.clear(); // more than a screenful (menu.hpp)
        ++room_gen_;
    }
    Book b;
    if (dt == 0) b.room_slot = int32_t(slot);
    const std::optional<BigUint> idx = dt == 0 ? room_unit(slot) : loop_.unit_index(offset_loop_tile(dt), slot);
    if (!idx) b.empty = true;
    else try
    {
        b.index = *idx;
        const Space& sp = line().space;
        const bool compact_here = effective_mode() == FilterMode::Compact;
        if (on_listed())
        {
            // A listed item: its place in its shelf's list is its address.
            const ListedShelf& sh = listed_shelf();
            b.listed = b.index;
            b.hex = b.index.to_hex();
            // (how far along, from the top bits of each: the list may be longer than a double counts exactly)
            const size_t shift = sh.size().bit_length() > 53 ? sh.size().bit_length() - 53 : 0;
            BigUint at = b.index, all = sh.size();
            at >>= shift, all >>= shift;
            b.fraction = all.is_zero() ? 0.0 : std::stod(at.to_decimal()) / std::stod(all.to_decimal());
            if (!stack().empty())
            {
                std::optional<int> fail;
                // Judged ahead with the rest of the view (judge_listed_ahead), or now.
                const auto ahead = listed_ahead_gen_ == room_gen_ ? listed_ahead_.find(key) : listed_ahead_.end();
                if (ahead != listed_ahead_.end() && ahead->second.first == b.index) fail = ahead->second.second;
                else if (const auto u = sh.unit(b.index)) fail = stack().first_failure_at(*u, b.index, sh.size()); // (a degree window judges by place)
                if (ahead != listed_ahead_.end()) listed_ahead_.erase(ahead);
                if (fail)
                {
                    b.passes = *fail < 0;
                    if (!b.passes) b.failed_by = stack().filter_name(size_t(*fail));
                }
            }
        }
        else if (on_books())
        {
            if (compact_here)
            {
                // Only surviving books stand here, closed up, like a compact line.
                b.parts = book_sieve_->parts_at(b.index, mode_);
                b.hex = book_sieve_->hex_of(b.index);
                b.survivor = true;
                b.survivor_number = mode_ == AddressMode::Positional ? b.index : book_sieve_->rank(*b.parts);
                b.fraction = b.index.is_zero() ? 0.0 : std::pow(10.0, b.index.log10_approx() - book_sieve_->count().log10_approx());
            }
            else
            {
                b.parts = books_->parts_at(b.index, mode_);
                b.hex = books_->hex_of(b.index);
                b.fraction = b.index.is_zero() ? 0.0 : std::pow(10.0, b.index.log10_approx() - books_->size().log10_approx());
                if (book_sieve_ && !book_sieve_->empty())
                {
                    b.failed_by = book_sieve_->first_failure(*b.parts);
                    b.passes = b.failed_by.empty();
                }
            }
        }
        else if (on_composition())
        {
            // A track or movie: its cover, its title and its units, the units joined into one unit
            // of the joined line to be shown, played and saved.
            const Composition& c = comp();
            CompositionSpace::Parts p;
            if (compact_here)
            {
                // Only survivors stand here, closed up, like a compact line.
                p = c.sieve->parts_at(b.index, mode_);
                b.hex = c.sieve->hex_of(b.index);
                b.survivor = true;
                b.survivor_number = mode_ == AddressMode::Positional ? b.index : c.sieve->rank(p);
                b.fraction = b.index.is_zero() ? 0.0 : std::pow(10.0, b.index.log10_approx() - c.sieve->count().log10_approx());
            }
            else
            {
                p = c.space->parts_at(b.index, mode_);
                b.hex = c.space->hex_of(b.index);
                b.fraction = b.index.is_zero() ? 0.0 : std::pow(10.0, b.index.log10_approx() - c.space->size().log10_approx());
                if (c.sieve && !c.sieve->empty())
                {
                    b.failed_by = c.sieve->first_failure(p);
                    b.passes = b.failed_by.empty();
                }
            }
            b.cover = std::move(p.cover);
            b.title = std::move(p.title);
            b.unit = join_units(p.units, c.strands);
        }
        else if (on_worlds())
        {
            // A world: its cover, its title and its models, each placed in its cell with its turn.
            WorldSpace::Parts p;
            if (compact_here)
            {
                // Only survivors stand here, closed up, like a compact line.
                p = world_sieve_->parts_at(b.index, mode_);
                b.hex = world_sieve_->hex_of(b.index);
                b.survivor = true;
                b.survivor_number = mode_ == AddressMode::Positional ? b.index : world_sieve_->rank(p);
                b.fraction = b.index.is_zero() ? 0.0 : std::pow(10.0, b.index.log10_approx() - world_sieve_->count().log10_approx());
            }
            else
            {
                p = world_space_->parts_at(b.index, mode_);
                b.hex = world_space_->hex_of(b.index);
                b.fraction = b.index.is_zero() ? 0.0 : std::pow(10.0, b.index.log10_approx() - world_space_->size().log10_approx());
                if (world_sieve_ && !world_sieve_->empty())
                {
                    b.failed_by = world_sieve_->first_failure(p);
                    b.passes = b.failed_by.empty();
                }
            }
            b.cover = p.cover;
            b.title = p.title;
            b.world = std::move(p);
        }
        else if (on_ai())
        {
            // A model: its weights are its address (aispace-v1).
            if (compact_here)
            {
                // Only the surviving models stand here, closed up: slot i holds the survivor whose
                // compact address is i.
                const std::vector<uint32_t> u = ai_compact_->unit_at(b.index, mode_);
                b.ai = AiSpace::Digits(u.begin(), u.end());
                b.hex = ai_compact_->hex_of(b.index);
                b.survivor = true;
                b.survivor_number = mode_ == AddressMode::Positional ? b.index : ai_compact_->index_of(u, AddressMode::Positional);
                b.fraction = b.index.is_zero() ? 0.0 : std::pow(10.0, b.index.log10_approx() - ai_compact_->count().log10_approx());
            }
            else
            {
                b.ai = ai_space_->digits_at(b.index, mode_);
                b.hex = ai_space_->hex_of(b.index);
                b.fraction = b.index.is_zero() ? 0.0 : std::pow(10.0, b.index.log10_approx() - ai_space_->size().log10_approx());
                if (ai_stack_ && !ai_stack_->empty())
                {
                    const int fail = ai_stack_->first_failure(std::vector<uint32_t>(b.ai->begin(), b.ai->end()));
                    b.passes = fail < 0;
                    if (!b.passes) b.failed_by = ai_stack_->filter_name(size_t(fail));
                }
            }
        }
        else if (on_binary())
        {
            // A file: its title, its cover, and the file itself by its own positional index. Only
            // the left wall's slots hold files; the right wall is the edge.
            const uint32_t half = uint32_t(sieve::books_per_tile() / 2);
            if (slot >= half) b.empty = true;
            else if (compact_here)
            {
                // Only the surviving files stand here, closed up: slot i holds the survivor whose
                // compact address is i. Its bytes come from its survivor number (filekind.hpp).
                b.index = file_place(dt, slot, b.index);
                b.title = titled_[kBinaryLine]->blank_title();
                b.is_file = true;
                const auto found = dt == 0 && found_gen_ == room_gen_ ? found_.find(slot) : found_.end();
                if (found != found_.end())
                {
                    // Worked out ahead, with the rest of the room (find_room_files).
                    b.file_size = found->second.size;
                    b.head = std::move(found->second.head);
                    b.content = std::move(found->second.content);
                    found_.erase(found);
                }
                else
                {
                    const BinarySpace::Bytes f = binary_sieve_->file_at(b.index, mode_);
                    b.file_size = f.size();
                    b.head.assign(f.begin(), f.begin() + std::ptrdiff_t(std::min<size_t>(16, f.size())));
                    b.content = binary_space_->index_of(f, AddressMode::Positional);
                }
                b.survivor = true;
                b.survivor_number = binary_sieve_->rank_of_index(b.index, mode_);
                b.fraction = b.index.is_zero() ? 0.0 : std::pow(10.0, b.index.log10_approx() - binary_sieve_->count().log10_approx());
            }
            else
            {
                b.index = file_place(dt, slot, b.index);
                const TitledSpace& ts = *titled_[kBinaryLine];
                b.is_file = true; // its bytes and hex on demand: file_of(), hex_of()
                const auto found = dt == 0 && found_gen_ == room_gen_ ? found_.find(slot) : found_.end();
                bool judged = false;
                if (found != found_.end())
                {
                    // Worked out ahead, with the rest of the room (find_room_files).
                    b.title = std::move(found->second.title);
                    b.head = std::move(found->second.head);
                    b.file_size = found->second.size;
                    b.content = std::move(found->second.content);
                    judged = found->second.judged;
                    b.failed_by = std::move(found->second.failed_by);
                    found_.erase(found);
                }
                else
                {
                    TitledSpace::Parts tp = ts.parts_at(b.index, mode_);
                    b.title = std::move(tp.title);
                    b.head = file_head(tp.content, 16, b.file_size);
                    b.content = std::move(tp.content);
                }
                b.fraction = b.index.is_zero() ? 0.0 : std::pow(10.0, b.index.log10_approx() - ts.size().log10_approx());
                if (binary_sieve_ && !binary_sieve_->empty())
                {
                    // From its head alone, unless a filter needs the whole file (not-an-item-v1).
                    if (!judged)
                        b.failed_by = binary_sieve_->needs_file() ? binary_sieve_->first_failure_of(binary_space_->bytes_at(*b.content, AddressMode::Positional))
                                                                  : binary_sieve_->first_failure(b.head, b.file_size);
                    b.passes = b.failed_by.empty();
                }
            }
        }
        else if (on_models())
        {
            const TitledSpace& ts = *titled_[kModelsLine];
            if (compact_here)
            {
                // Only the surviving models stand here, closed up: slot i holds the survivor whose
                // compact address is i, its model worked out from its survivor number.
                const BigUint content = model_sieve_->model_at(b.index, mode_);
                b.title = ts.blank_title();
                b.model = model_space_->parts_at(content, AddressMode::Positional);
                b.hex = model_sieve_->hex_of(b.index);
                b.survivor = true;
                b.survivor_number = model_sieve_->rank_of_index(b.index, mode_);
                b.fraction = b.index.is_zero() ? 0.0 : std::pow(10.0, b.index.log10_approx() - model_sieve_->count().log10_approx());
            }
            else
            {
                // A titled model: its title, and the model itself by its own positional index.
                const TitledSpace::Parts tp = ts.parts_at(b.index, mode_);
                b.title = tp.title;
                b.model = model_space_->parts_at(tp.content, AddressMode::Positional);
                b.hex = ts.hex_of(b.index);
                b.fraction = b.index.is_zero() ? 0.0 : std::pow(10.0, b.index.log10_approx() - ts.size().log10_approx());
                if (model_sieve_ && !model_sieve_->empty())
                {
                    b.failed_by = model_sieve_->first_failure(tp.content);
                    b.passes = b.failed_by.empty();
                }
            }
        }
        else if (compact_here && !guided_on() && full_here(li_))
        {
            // Full: the survivors, each with every title and cover, as a titled line (below) but
            // with its content the survivor's number, in positional order.
            const TitledSpace& ts = *full_[size_t(li_)];
            const TitledSpace::Parts tp = ts.parts_at(b.index, mode_);
            b.cover = tp.cover;
            b.title = tp.title;
            b.unit = compact().unit_at(tp.content, AddressMode::Positional);
            b.survivor = true;
            b.survivor_number = tp.content;
            b.hex = ts.hex_of(b.index);
            b.fraction = b.index.is_zero() ? 0.0 : std::pow(10.0, b.index.log10_approx() - ts.size().log10_approx());
        }
        else if (compact_here && !guided_on())
        {
            // Only survivors stand here: slot i holds the survivor whose compact address is i
            // (its survivor number, or in scrambled order a keyed shuffle of it).
            const CompactLine& cl = compact();
            b.unit = cl.unit_at(b.index, mode_);
            b.survivor = true;
            b.survivor_number = mode_ == AddressMode::Positional ? b.index : cl.ranker().rank(b.unit);
            b.hex = cl.hex_of(b.index);
            b.fraction = b.index.is_zero() ? 0.0 : std::pow(10.0, b.index.log10_approx() - cl.count().log10_approx());
        }
        else if (guided_on())
        {
            const GuidedLine& g = guided();
            BigUint point = b.index;
            point <<= g.scale_bits() - zoom_;
            b.guided = true;
            b.unit = g.unit_at(point);
            b.hex = g.hex_of(point, zoom_);
            b.fraction = g.fraction(point);
            const auto c = g.code(b.unit);
            b.bits = c.bits;
            b.own_hex = c.hex;
            if (compact_here)
            {
                b.survivor = true;
                b.survivor_number = compact().ranker().rank(b.unit);
            }
        }
        else if (const TitledSpace* ts = titled_here())
        {
            // A titled unit: its cover (audio and video), its title, and its content, which is the
            // unit of the line as it was, by its own positional index (its digits read as a number).
            const TitledSpace::Parts tp = ts->parts_at(b.index, mode_);
            b.cover = tp.cover;
            b.title = tp.title;
            b.unit = sp.unit_at_place(tp.content); // (on a line of a range of lengths, its place)
            b.hex = ts->hex_of(b.index);
            b.fraction = b.index.is_zero() ? 0.0 : std::pow(10.0, b.index.log10_approx() - ts->size().log10_approx());
        }
        else
        {
            const auto address = b.index.to_digits(sp.base(), sp.address_length());
            b.unit = sp.unit_of_address(address, mode_);
            b.hex = sp.hex_of(address);
            b.fraction = sp.fraction_of(address);
        }
        if (!on_books() && !on_models() && !on_worlds() && !on_ai() && !on_listed() && !on_composition() && !b.survivor && !stack().empty())
        {
            sieve::cli::timings::Scope timed_filters("hallway.item.filters");
            const int fail = stack().first_failure(b.unit);
            b.passes = fail < 0;
            if (!b.passes) b.failed_by = stack().filter_name(size_t(fail));
        }
        if (b.survivor) b.survivor_label = short_big(b.survivor_number);
        sieve::cli::timings::Scope timed_vault("hallway.item.vault");
        // The vault: kept in its place, never shown. Pictures are checked on a worker, the item
        // held back meanwhile; anything else here is quick.
        VaultCheck check = vault_check(b);
        if (check.pictures())
        {
            b.withheld = b.vault_pending = true;
            vault_queue(key, std::move(check));
        }
        else b.withheld = check.verdict();
    }
    catch (const std::exception& e)
    {
        // Never let one book stop the frame: show the slot as empty and say why.
        b = Book{};
        b.empty = true;
        warn(trf("msg.cannot_show", {e.what()}));
    }
    return cache_.emplace(key, std::move(b)).first->second;
}

std::optional<float> Hallway::slot_dim(int64_t dt, uint32_t slot)
{
    const FilterMode fm = effective_mode();
    const Book& b = book(dt, slot);
    float dim = 0;
    // Mark: items that fail the filters are drawn faint, so survivors stand out. Hide: they are left out.
    if ((fm == FilterMode::Mark || fm == FilterMode::Hide) && !b.passes)
    {
        if (fm == FilterMode::Hide) return std::nullopt;
        dim = 0.8f;
    }
    if (fm == FilterMode::Excluded && b.passes) return std::nullopt; // only what the stack excludes
    if (b.withheld) // the vault (or its verdict still to come): blank, and never in the excluded view
    {
        if (fm == FilterMode::Excluded) return std::nullopt;
        dim = 0.8f;
    }
    return dim;
}

std::optional<float> Hallway::slot_dim_this_frame(int64_t dt, uint32_t slot)
{
    // (Thin: the rooms either side stand bare, never kept, and cost nothing to ask.)
    if (item_allowance_ && !(thin() && dt != 0) && !cache_.count(dt * int64_t(sieve::books_per_tile()) + slot))
    {
        // The allowance runs from the first item this frame works out, so however long the rest
        // of the frame takes, some are worked out every frame and the shelves always fill.
        const Uint64 now = SDL_GetTicksNS();
        if (items_until_ == 0) items_until_ = now + Uint64(face_ms_per_frame() * 1e6);
        if (now <= items_until_) return slot_dim(dt, slot);
        const FilterMode fm = effective_mode();
        if (fm == FilterMode::Hide || fm == FilterMode::Excluded) return std::nullopt;
        return 0.8f;
    }
    return slot_dim(dt, slot);
}

// The unit's position in its loop under the current ordering. In guided order the zoom is
// set to the length of the unit's address, so the unit sits exactly on a book.
const TitledSpace* Hallway::titled_of(int i) const
{
    if (i < 0 || i >= kLines || !titled_[size_t(i)]) return nullptr;
    if (i == kModelsLine || i == kBinaryLine) return titled_[size_t(i)].get();
    if (guided_at(i)) return nullptr; // guided order: the content alone, for now
    if (effective_mode(i) == FilterMode::Compact) return full_here(i) ? full_[size_t(i)].get() : nullptr; // compact: the content's survivors alone
    return titled_[size_t(i)].get();
}

const TitledSpace* Hallway::titled_here() const { return titled_of(li_); }

std::string Hallway::title_text(const Book& b) const
{
    if (b.listed && on_listed()) return listed_shelf().title(*b.listed);
    const TitledSpace* ts = titled_of(li_);
    const std::optional<Space>* title = on_composition() ? &comp().space->title_space()
                                        : on_worlds()    ? &world_space_->title_space()
                                        : ts             ? &ts->title_space()
                                                         : nullptr;
    if (!title || b.title.empty() || !*title) return {};
    std::u32string t = (*title)->text_of(b.title);
    while (!t.empty() && (t.back() == U' ' || t.back() == 0)) t.pop_back();
    while (!t.empty() && (t.front() == U' ' || t.front() == 0)) t.erase(t.begin());
    return utf8_encode(t);
}

BigUint Hallway::index_of(const Space::Digits& unit)
{
    if (guided_on())
    {
        const GuidedLine& g = guided();
        const auto c = g.code(unit);
        zoom_ = uint32_t(std::max<size_t>(1, c.bits));
        BigUint i = c.point;
        i >>= g.scale_bits() - zoom_;
        return i;
    }
    if (on_composition())
    {
        const CompositionSpace::Parts p = composition_of(unit);
        return effective_mode() == FilterMode::Compact ? comp().sieve->index_of(p, mode_) : comp().space->index_of(p, mode_);
    }
    if (effective_mode() == FilterMode::Compact)
    {
        // Full: a unit warped in on its own carries a blank title and cover there too.
        if (const TitledSpace* ts = full_here(li_) ? full_[size_t(li_)].get() : nullptr)
            return ts->index_of({ts->blank_cover(), ts->blank_title(), compact().ranker().rank(unit)}, mode_);
        return compact().index_of(unit, mode_);
    }
    // On a titled line a unit warped in on its own carries a blank title and a blank cover.
    if (const TitledSpace* ts = titled_here())
        return ts->index_of({ts->blank_cover(), ts->blank_title(), line().space.place_of(unit)}, mode_);
    return BigUint::from_digits(line().space.address_digits(unit, mode_), line().space.base());
}

// Go to a unit: its slot in the first copy of the loop, facing it. In compact mode a unit
// that fails the stack has no shelf; it is shown in hand instead (SPECIFICATIONS 6.4).
// A track or movie from one unit of its joined line, as warped in: the units split strand by
// strand, with a blank cover and a blank title, as a unit warped in on its own has on a titled line.
CompositionSpace::Parts Hallway::composition_of(const Space::Digits& joined) const
{
    const CompositionSpace& cs = *comp().space;
    CompositionSpace::Parts p;
    p.cover.assign(cs.cover_space().unit_length(), 0);
    if (cs.title_space()) p.title.assign(cs.title_space()->unit_length(), 0);
    p.units = split_units(joined, comp().strands, cs.units());
    return p;
}

void Hallway::go_to_unit(const Space::Digits& unit, bool open)
{
    if (on_composition())
    {
        go_to_composition(composition_of(unit), open);
        return;
    }
    if (effective_mode() == FilterMode::Compact)
    {
        std::string failed_by;
        if (const int fail = stack().first_failure(unit); fail >= 0) failed_by = stack().filter_name(size_t(fail));
        if (!failed_by.empty())
        {
            Book b;
            b.unit = unit;
            const auto address = line().space.address_digits(unit, AddressMode::Positional);
            b.hex = line().space.hex_of(address);
            b.fraction = line().space.fraction_of(address);
            b.passes = false;
            b.failed_by = failed_by;
            b.withheld = vault_withholds(b);
            drop_in_hand();
            in_hand_ = b;
            hand_tab_ = 0;
            in_hand_where_ = trf("hand.not_shelved", {b.failed_by});
            refuse_if_withheld();
            return;
        }
    }
    place(index_of(unit), open);
}

// A track or movie: go to it, face it, and optionally open it. In compact mode one the filters set
// aside has no shelf, and is shown in hand with its full address, as a unit is.
void Hallway::go_to_composition(const CompositionSpace::Parts& p, bool open)
{
    const Composition& c = comp();
    if (effective_mode() == FilterMode::Compact)
    {
        const std::string fail = c.sieve->first_failure(p);
        if (fail.empty())
        {
            place(c.sieve->index_of(p, mode_), open);
            return;
        }
        Book b;
        b.cover = p.cover;
        b.title = p.title;
        b.unit = join_units(p.units, c.strands);
        const BigUint index = c.space->index_of(p, AddressMode::Positional);
        b.index = index;
        b.hex = c.space->hex_of(index);
        b.fraction = index.is_zero() ? 0.0 : std::pow(10.0, index.log10_approx() - c.space->size().log10_approx());
        b.passes = false;
        b.failed_by = fail;
        b.withheld = vault_withholds(b);
        drop_in_hand();
        in_hand_ = b;
        hand_tab_ = 0;
        in_hand_where_ = trf("hand.not_shelved", {fail});
        refuse_if_withheld();
        return;
    }
    place(c.space->index_of(p, mode_), open);
}

// The books line: go to a book, face it, and optionally open it.
// A file on the binary line, with a blank title and cover, as a unit warped in on its own has.
void Hallway::go_to_file(const BinarySpace::Bytes& f, bool open, const Space::Digits* title, const Space::Digits* cover)
{
    const TitledSpace& ts = *titled_[kBinaryLine];
    const BigUint content = binary_space_->index_of(f, AddressMode::Positional);
    if (effective_mode() == FilterMode::Compact)
    {
        // Compact: a surviving file by its compact address (its title is not kept there); one the
        // filters set aside has no shelf, and is shown in hand, as on the other lines.
        const std::string fail = binary_sieve_->first_failure_of(f);
        if (fail.empty())
        {
            place(binary_sieve_->index_of(f, mode_), open);
            return;
        }
        Book b;
        b.is_file = true;
        b.index = ts.index_of({ts.blank_cover(), title ? *title : ts.blank_title(), content}, AddressMode::Positional);
        b.title = title ? *title : ts.blank_title();
        b.content = content;
        b.file_size = f.size();
        b.head.assign(f.begin(), f.begin() + std::ptrdiff_t(std::min<size_t>(16, f.size())));
        b.passes = false;
        b.failed_by = fail;
        drop_in_hand();
        in_hand_ = b;
        hand_tab_ = 0;
        in_hand_where_ = trf("hand.not_shelved", {fail});
        refuse_if_withheld();
        return;
    }
    place(ts.index_of({cover ? *cover : ts.blank_cover(), title ? *title : ts.blank_title(), content}, mode_), open);
}

void Hallway::go_to_book(const BookSpace::Parts& p, bool open)
{
    if (effective_mode() == FilterMode::Compact)
    {
        const std::string fail = book_sieve_->first_failure(p);
        if (!fail.empty())
        {
            // Not on the shelves: shown in hand, with its full (uncompacted) address.
            Book b;
            b.parts = p;
            const BigUint index = books_->index_of(p, AddressMode::Positional);
            b.index = index;
            b.hex = books_->hex_of(index);
            b.fraction = index.is_zero() ? 0.0 : std::pow(10.0, index.log10_approx() - books_->size().log10_approx());
            b.passes = false;
            b.failed_by = fail;
            drop_in_hand();
            in_hand_ = b;
            hand_tab_ = 0;
            in_hand_where_ = trf("hand.not_shelved", {fail});
            book_page_ = 0;
            return;
        }
        place(book_sieve_->index_of(p, mode_), open);
    }
    else place(books_->index_of(p, mode_), open);
    book_page_ = 0;
}

// A book record (sieve bind) as a book of this line: its title, cover and pages must have the
// line's shape. A missing cover or title is shown blank, and missing pages are blank pages.
BookSpace::Parts Hallway::parts_of_record(const std::string& path)
{
    std::ifstream in(std::filesystem::path(path), std::ios::binary);
    if (!in) throw std::runtime_error("cannot open '" + path + "'");
    const std::string text((std::istreambuf_iterator<char>(in)), {});
    const sieve::cli::Book book = parse_book(text);
    const auto decoded = decode_book(book);
    if (book_id(decoded) != book.id) throw std::runtime_error("the book's content does not match its id");
    try
    {
        return record_parts(decoded, *books_);
    }
    catch (const std::invalid_argument& e)
    {
        throw std::runtime_error(trf("msg.book_shape", {e.what()}));
    }
}

// Teleport to a unit's slot in the first copy of the loop (where position = address), face
// it, and optionally open it.
void Hallway::place(const BigUint& unit, bool open)
{
    const BigUint index = on_binary() ? loop_pos(unit) : unit; // binary's files stand on one wall
    tile_ = LineLoop::tile_of(index);
    rebase();
    const uint32_t slot = LineLoop::slot_of(index);
    face(slot);
    drop_in_hand();
    book_page_ = 0;
    if (open)
    {
        in_hand_ = book(0, slot);
        hand_tab_ = 0;
        in_hand_where_ = trf("hand.where", {tile_label_, std::to_string(slot)});
        refuse_if_withheld();
    }
}

// Stand in the corridor facing the book in `slot` of the current tile.
void Hallway::face(uint32_t slot)
{
    const BookSlot b = BookSlot::of(0, slot);
    Vec3 f[4];
    book_face(0, b.side, b.row, b.col, f, sizes_vary());
    const Vec3 centre = (f[0] + f[2]) * 0.5f;
    const float sx = b.side == Side::Left ? 1.0f : -1.0f;
    cam_.pos = {0.3f * sx, 1.6f, centre.z + 1.2f};
    const Vec3 d = centre - cam_.pos;
    cam_.yaw = std::atan2(d.x, d.z);
    cam_.pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
}

void Hallway::message(const std::string& m)
{
    message_ = m;
    message_until_ = SDL_GetTicks() + 6000;
    message_warns_ = false;
}

void Hallway::warn(const std::string& m)
{
    message_ = m;
    message_until_ = SDL_GetTicks() + 10000; // longer: it is the one to read
    message_warns_ = true;
}

// The book the camera is looking at, or else the first book of the tile: the reference for
// changing ordering or zoom.
const Hallway::Book* Hallway::reference_book()
{
    if (hover_)
    {
        const Book& b = book(hover_->tile, hover_->slot());
        if (!b.empty) return &b;
    }
    const Book& b = book(0, 0);
    return b.empty ? nullptr : &b;
}

// positional -> scrambled -> guided (if this line has a model) -> positional, keeping the book
// you are looking at in front of you.
// A listed item in hand a step deeper (d > 0) or back, within what its shelf draws; said where it stops.
void Hallway::listed_step(int d)
{
    if (!in_hand_ || !in_hand_->listed || !on_listed()) return;
    const ListedShelf& sh = listed_shelf();
    const uint32_t most = sh.deepest(*in_hand_->listed);
    held_depth(); // (its first depth, if it has just come into your hands)
    if (d > 0 && listed_depth_ >= most) message(trf("msg.listed.deepest", {std::to_string(most)}));
    else if (d < 0 && listed_depth_ == 0) message(tr("msg.listed.first"));
    else
    {
        listed_depth_ = d > 0 ? listed_depth_ + 1 : listed_depth_ - 1;
        message(trf("msg.listed.depth", {std::to_string(listed_depth_), std::to_string(most)}));
        if (view_open_) view_show(view_at_); // (the viewer drawn again at the new depth)
    }
}

void Hallway::cycle_ordering()
{
    if (on_listed())
    {
        message(tr("msg.ordering.listed")); // (one ordering: the list's own)
        return;
    }
    if (on_binary())
    {
        // Positional and scrambled only, keeping the file you are looking at, title, cover and all.
        const Book* ref = reference_book();
        const Book keep = ref ? *ref : Book{};
        if (keep.is_file) (void)file_of(keep); // worked out in the old ordering, before it changes
        mode_ = mode_ == AddressMode::Positional ? AddressMode::Scrambled : AddressMode::Positional;
        rebase();
        if (keep.is_file) go_to_file(file_of(keep), false, &keep.title, &keep.cover);
        message(trf(mode_ == AddressMode::Positional ? "msg.ordering.positional" : "msg.ordering.scrambled", {ordering_name()}));
        return;
    }
    if (on_books())
    {
        const Book* ref = reference_book();
        const auto parts = ref ? ref->parts : std::nullopt;
        mode_ = mode_ == AddressMode::Positional ? AddressMode::Scrambled : AddressMode::Positional;
        rebase();
        if (parts) go_to_book(*parts, false);
        message(trf(mode_ == AddressMode::Positional ? "msg.ordering.books_positional" : "msg.ordering.books_scrambled", {ordering_name()}));
        return;
    }
    if (on_ai())
    {
        // A model keeps its weights across the change: the same model, at its other address.
        const Book* ref = reference_book();
        const std::optional<AiSpace::Digits> digits = ref && !ref->empty ? ref->ai : std::nullopt;
        mode_ = mode_ == AddressMode::Positional ? AddressMode::Scrambled : AddressMode::Positional;
        rebase();
        if (digits) place(ai_space_->index_of(*digits, mode_), false);
        message(trf(mode_ == AddressMode::Positional ? "msg.ordering.positional" : "msg.ordering.scrambled", {ordering_name()}));
        return;
    }
    if (on_worlds())
    {
        // A world keeps its cover, title and models across the change, as a book does.
        const Book* ref = reference_book();
        const std::optional<WorldSpace::Parts> parts = ref && !ref->empty ? ref->world : std::nullopt;
        mode_ = mode_ == AddressMode::Positional ? AddressMode::Scrambled : AddressMode::Positional;
        rebase();
        if (parts)
        {
            const bool compact = effective_mode() == FilterMode::Compact;
            if (!compact || world_sieve_->first_failure(*parts).empty())
                place(compact ? world_sieve_->index_of(*parts, mode_) : world_space_->index_of(*parts, mode_), false);
        }
        message(trf(mode_ == AddressMode::Positional ? "msg.ordering.positional" : "msg.ordering.scrambled", {ordering_name()}));
        return;
    }
    if (on_composition())
    {
        // A track or movie keeps its cover and title across the change, as a book does.
        const Book* ref = reference_book();
        std::optional<CompositionSpace::Parts> parts;
        if (ref && !ref->empty)
        {
            parts = composition_of(ref->unit);
            parts->cover = ref->cover;
            parts->title = ref->title;
        }
        mode_ = mode_ == AddressMode::Positional ? AddressMode::Scrambled : AddressMode::Positional;
        rebase();
        if (parts)
            place(effective_mode() == FilterMode::Compact ? comp().sieve->index_of(*parts, mode_) : comp().space->index_of(*parts, mode_), false);
        message(trf(mode_ == AddressMode::Positional ? "msg.ordering.positional" : "msg.ordering.scrambled", {ordering_name()}));
        return;
    }
    const Book* ref = reference_book();
    const Space::Digits unit = ref ? ref->unit : Space::Digits{};
    if (guided_on()) { guided_ = false; mode_ = AddressMode::Positional; }
    else if (mode_ == AddressMode::Positional) mode_ = AddressMode::Scrambled;
    else if (line().guided) guided_ = true;
    else mode_ = AddressMode::Positional;
    rebase();
    if (ref) go_to_unit(unit, false);
    const char* what = guided_on() ? "msg.ordering.guided" : mode_ == AddressMode::Positional ? "msg.ordering.positional" : "msg.ordering.scrambled";
    message(trf(what, {ordering_name()}));
}

// Guided order: change the spacing of the books, keeping the point you are looking at.
void Hallway::zoom_by(int delta)
{
    if (on_listed())
    {
        message(tr("msg.zoom.listed"));
        return;
    }
    if (!guided_on())
    {
        message(tr(line().guided && !on_books() ? "msg.zoom.press_m" : "msg.zoom.no_model"));
        return;
    }
    const Book* ref = reference_book();
    BigUint point;
    if (ref)
    {
        point = ref->index;
        point <<= guided().scale_bits() - zoom_;
    }
    zoom_ = uint32_t(std::clamp<int64_t>(int64_t(zoom_) + delta, 1, int64_t(guided().scale_bits())));
    point >>= guided().scale_bits() - zoom_;
    place(point, false);
    message(trf(delta < 0 ? "msg.zoom.out" : "msg.zoom.in",
                {std::to_string(zoom_), zoom_ < 64 ? "1/" + std::to_string(uint64_t(1) << zoom_) : "2^-" + std::to_string(zoom_)}));
}

bool Hallway::warp(const std::string& input)
{
    try
    {
        // A world has no form to warp in from yet: its address (G), or sieve world --compose.
        if (on_worlds()) throw std::invalid_argument(tr("msg.warp.worlds"));
        if (on_ai()) throw std::invalid_argument(tr("msg.warp.ai"));
        if (on_listed())
        {
            // A listed item by its name (a fractal's id; "index" for the first book).
            const auto at = listed_shelf().find(input);
            if (!at)
            {
                // (where a setting keeps it off the line, the setting and where it is changed)
                const std::string why = listed_shelf().not_found(input);
                throw std::invalid_argument(why.empty() ? trf("msg.warp.listed", {input}) : why);
            }
            trail_.clear();
            place(*at, true);
            message(trf("msg.goto.done", {input}));
            return true;
        }
        if (on_books())
        {
            // A book record, bound with sieve bind.
            go_to_book(parts_of_record(input), true);
            trail_.clear();
            message(trf("msg.opened_book", {input}));
            return true;
        }
        if (on_binary())
        {
            // A file, if the input names one; otherwise the text itself, as its UTF-8 bytes.
            BinarySpace::Bytes bytes;
            std::error_code ec;
            // The typed text is UTF-8; the path is built from it as UTF-8, so Windows finds the file too.
            const std::filesystem::path path(std::u8string(input.begin(), input.end()));
            Space::Digits title = titled_[kBinaryLine]->blank_title();
            if (std::filesystem::is_regular_file(path, ec))
            {
                std::ifstream in(path, std::ios::binary);
                bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
                const std::u8string name = path.filename().u8string();
                title = title_for_name(std::string(name.begin(), name.end())); // its name is its title
                walked_names_[cli::sha256_hex(bytes)] = std::string(name.begin(), name.end());
            }
            else bytes.assign(input.begin(), input.end());
            cli::vault::check_bytes(bytes, "the file"); // the vault: refused before it has a place
            clear_faces();
            busy(tr("locating"), [&] { // a file of megabytes takes seconds to place
                go_to_file(bytes, true, &title);
                warm_room();
            });
            trail_.clear();
            message(trf("msg.warped.file", {std::to_string(bytes.size())}));
            return true;
        }
        Args a;
        a.opts["line"] = to_string(line().kind);
        if (line().kind == LineKind::Image || line().kind == LineKind::Video || on_sound()) a.opts["file"] = input;
        else a.positional = {input};
        const WarpInput w = read_warp_input(line(), a);
        if (w.units.empty()) throw std::invalid_argument(tr("msg.warp.empty"));
        trail_ = w.units;
        trail_index_ = 0;
        go_to_unit(trail_[0], true);
        message(trf(trail_.size() > 1 ? "msg.warped.trail" : "msg.warped", {w.report.front()}));
        return true;
    }
    catch (const std::exception& e)
    {
        warn(trf("msg.warp.failed", {e.what()}));
        return false;
    }
}

// An address (hex), a percentage (P%), or a corridor tile (@T).
void Hallway::go_to_ai(const sieve::AiSpace::Digits& given)
{
    if (!on_ai() || given.size() != ai_space_->weights()) return;
    AiSpace::Digits d = given;
    std::string said = tr("msg.harness.go");
    if (ai_stack_ && !ai_stack_->empty() && effective_mode() != FilterMode::Off)
    {
        // A trained model is seldom its class's canonical form: where the filters set it aside and its
        // canonical form (which says the same) passes, that is the one shelved.
        auto fails = [&](const AiSpace::Digits& x) { return ai_stack_->first_failure(std::vector<uint32_t>(x.begin(), x.end())); };
        int fail = fails(d);
        if (fail >= 0)
        {
            const AiSpace::Digits c = ai_space_->canonical_of(d);
            if (fails(c) < 0) d = c, fail = -1, said = tr("msg.harness.go.canonical");
        }
        if (fail >= 0 && effective_mode() == FilterMode::Compact)
        {
            message(trf("msg.harness.go.filtered", {ai_stack_->filter_name(size_t(fail))}));
            return;
        }
    }
    trail_.clear();
    const std::vector<uint32_t> u(d.begin(), d.end());
    place(effective_mode() == FilterMode::Compact ? ai_compact_->index_of(u, mode_) : ai_space_->index_of(d, mode_), true);
    message(said);
}

bool Hallway::go_to(std::string input)
{
    try
    {
        input.erase(std::remove(input.begin(), input.end(), ' '), input.end());
        if (input.empty()) throw std::invalid_argument(tr("msg.goto.empty"));
        if (input[0] == '@')
        {
            tile_ = TileIndex::parse(input.substr(1));
            rebase();
            face(0);
            drop_in_hand();
            trail_.clear();
            message(trf("msg.goto.tile", {tile_label_}));
            return true;
        }
        BigUint index;
        if (input.back() == '%')
        {
            // "36.5%" -> 365 / 10^3
            const std::string num = input.substr(0, input.size() - 1);
            const size_t dot = num.find('.');
            std::string digits = num;
            uint32_t decimals = 2;
            if (dot != std::string::npos)
            {
                digits = num.substr(0, dot) + num.substr(dot + 1);
                decimals += uint32_t(num.size() - dot - 1);
            }
            if (digits.empty() || digits.size() > 9 || digits.find_first_not_of("0123456789") != std::string::npos)
                throw std::invalid_argument(tr("msg.goto.percent"));
            // floor(p / 10^decimals * loop units)
            index = line_units();
            index.mul_small(uint32_t(std::stoul(digits)));
            for (uint32_t i = 0; i < decimals; ++i) index.divmod_small(10);
            if (index >= line_units()) throw std::invalid_argument(tr("msg.goto.below100"));
        }
        else if (guided_on())
        {
            const GuidedLine& g = guided();
            const BigUint point = g.point_of(input);
            zoom_ = uint32_t(std::clamp<size_t>(4 * input.size(), 1, g.scale_bits()));
            index = point;
            index >>= g.scale_bits() - zoom_;
        }
        else if (on_models()) index = effective_mode() == FilterMode::Compact ? model_sieve_->parse(input) : titled_[kModelsLine]->parse(input);
        else if (on_binary()) index = effective_mode() == FilterMode::Compact ? binary_sieve_->parse(input) : titled_[kBinaryLine]->parse(input);
        else if (on_books()) index = effective_mode() == FilterMode::Compact ? book_sieve_->parse(input) : books_->parse(input);
        else if (on_composition()) index = effective_mode() == FilterMode::Compact ? comp().sieve->parse(input) : comp().space->parse(input);
        else if (on_worlds()) index = effective_mode() == FilterMode::Compact ? world_sieve_->parse(input) : world_space_->parse(input);
        else if (on_ai()) index = effective_mode() == FilterMode::Compact ? ai_compact_->parse(input) : ai_space_->parse(input);
        else if (on_listed())
        {
            // Its place in the list, in hex as the shelves show it, or its name.
            if (const auto at = listed_shelf().find(input)) index = *at;
            else if (const std::string why = listed_shelf().not_found(input); !why.empty()) throw std::invalid_argument(why);
            else index = BigUint::from_hex(input);
            if (index >= listed_shelf().size()) throw std::invalid_argument(trf("msg.goto.listed_past", {listed_shelf().size().to_decimal()}));
        }
        else if (effective_mode() == FilterMode::Compact) // a compact address, as the books show (full: with its title and cover)
            index = full_here(li_) ? full_[size_t(li_)]->parse(input) : compact().parse(input);
        else if (const TitledSpace* ts = titled_here()) index = ts->parse(input);
        else index = BigUint::from_digits(line().space.parse_address(input), line().space.base());
        trail_.clear();
        refused_ = false;
        place(index, true);
        if (!refused_) message(trf("msg.goto.done", {input})); // else "withheld" stands
        return true;
    }
    catch (const std::exception& e)
    {
        warn(trf("msg.goto.failed", {e.what()}));
        return false;
    }
}

void Hallway::go_to_world(const WorldSpace::Parts& p)
{
    try
    {
        if (!on_worlds()) throw std::invalid_argument("not on the worlds line");
        world_space_->check(p);
        const bool compact = effective_mode() == FilterMode::Compact;
        if (compact)
            if (const std::string fail = world_sieve_->first_failure(p); !fail.empty())
                throw std::invalid_argument("it does not pass the worlds line's filters (" + fail + ")");
        const BigUint index = compact ? world_sieve_->index_of(p, mode_) : world_space_->index_of(p, mode_);
        trail_.clear();
        refused_ = false;
        place(index, true);
        if (!refused_) message(trf("msg.goto.done", {compact ? world_sieve_->hex_of(index) : world_space_->hex_of(index)}));
    }
    catch (const std::exception& e)
    {
        warn(trf("msg.goto.failed", {e.what()}));
    }
}

void Hallway::step_trail(int dir)
{
    if (trail_.size() < 2) return;
    trail_index_ = (trail_index_ + trail_.size() + size_t(dir)) % trail_.size();
    go_to_unit(trail_[trail_index_], true);
    message(trf("msg.trail", {std::to_string(trail_index_ + 1), std::to_string(trail_.size())}));
}

// ---- movement and doors
void Hallway::update(float dt, const bool* keys)
{
    // (walking's keys from the registry, as set: IDEAS 19.199)
    namespace hk = hallway_keys;
    auto held = [keys](const std::string& id) { return Keys::get().held(id, keys); };
    // What your character is doing (IDEAS 19.186), for the animation it plays: reading what you hold,
    // standing, walking, or running with Shift.
    {
        const bool still = input_ != Input::None || nav_open_ || pause_open_ || locator_.is_open();
        const bool moving = !still && !in_hand_ && (held(hk::kForward) || held(hk::kBack) || held(hk::kLeft) || held(hk::kRight));
        action_now_ = in_hand_ ? sieve::Action::Read : moving ? (held(hk::kRun) ? sieve::Action::Run : sieve::Action::Walk) : sieve::Action::Idle;
    }
    // Holding a book, you stand still: walking or turning under an open book is disorienting.
    if (input_ != Input::None || in_hand_ || nav_open_ || pause_open_ || locator_.is_open()) return;
    // Your stride shrinks as the hallway grows to fit your character (hall_scale_).
    const float speed = (held(hk::kRun) ? 9.0f : 3.0f) / hall_scale_;
    const Vec3 fwd = {std::sin(cam_.yaw), 0, std::cos(cam_.yaw)};
    const Vec3 right = {std::cos(cam_.yaw), 0, -std::sin(cam_.yaw)};
    Vec3 move{};
    if (held(hk::kForward)) move = move + fwd;
    if (held(hk::kBack)) move = move - fwd;
    if (held(hk::kRight)) move = move + right;
    if (held(hk::kLeft)) move = move - right;
    if (held(hk::kTurnLeft)) cam_.yaw -= 1.8f * dt;
    if (held(hk::kTurnRight)) cam_.yaw += 1.8f * dt;
    if (dot(move, move) > 0) move_by(normalize(move) * (speed * dt));
}

void Hallway::move_by(Vec3 d)
{
    // A doorway lets you through the wall; the binary line's open side has no wall and no
    // door, so out there the short wall stops you wherever you are along the tile.
    auto in_door = [this](float x, float z) {
        if (on_binary() && x * drop_sign() > 0) return false;
        return z > kDoorStart + 0.15f && z < kDoorEnd - 0.15f;
    };
    const float lo = walk_lo(), hi = walk_hi();
    Vec3 p = cam_.pos + d;
    // Walls stop you except in a doorway; once in a doorway you cannot slide along inside the wall.
    if ((p.x < lo || p.x > hi) && !in_door(p.x, p.z))
    {
        if (cam_.pos.x < lo || cam_.pos.x > hi) p.z = cam_.pos.z;
        else p.x = std::clamp(p.x, lo, hi);
    }
    cam_.pos = p;
    while (cam_.pos.z >= kTile) { cam_.pos.z -= kTile; move_tiles(1); }
    while (cam_.pos.z < 0) { cam_.pos.z += kTile; move_tiles(-1); }
    // The door is in the wall, and on the binary line there is only one wall.
    const bool left_door = !on_binary() || binary_shelf_ == 0, right_door = !on_binary() || binary_shelf_ == 1;
    if (cam_.pos.x < -(kHalfWidth + 0.05f) && left_door) cross(Side::Left);
    else if (cam_.pos.x > kHalfWidth + 0.05f && right_door) cross(Side::Right);
}

void Hallway::jump_tiles(int64_t n)
{
    if (in_hand_)
    {
        message(tr("msg.holding"));
        return;
    }
    move_tiles(n);
    message(trf("msg.jumped", {std::to_string(n), std::to_string(n * int64_t(sieve::books_per_tile()))}));
}

// A door keeps your corridor position and changes the line reading it: left wall to the next
// line, right wall to the previous one. You come in through the opposite wall's door.
//
// The binary line is the exception. It has one wall, the left, and one door in it, and that door
// leads back to the line you came from. From image you walk out of image's right wall and into
// binary's left, as between any two lines. From AI, the last, you walk out of its left wall, and the
// only door in binary is also in its left wall: so you are turned round, and come out of that
// door facing into the room, with the line running the other way from you. Going back to AI
// turns you round again. The room itself never turns: it is one line, met from either end.
void Hallway::cross(Side side)
{
    int to = side == Side::Left ? (li_ + 1) % kLines : (li_ + kLines - 1) % kLines;
    bool turn = false;
    if (on_binary())
    {
        to = binary_from_;
        turn = to != (li_ + 1) % kLines; // back to the last line (AI), through its left wall
    }
    else if (to == kBinaryLine)
    {
        binary_from_ = li_;
        turn = side == Side::Left; // from the last line's left wall into binary's left wall
    }
    const float out = (kHalfWidth - 0.1f) * (side == Side::Left ? 1.0f : -1.0f);
    cam_.pos.x = turn ? -out : out;
    if (turn) cam_.yaw += 3.14159265f;
    drop_in_hand();
    trail_.clear(); // a warped trail belongs to the line it was warped on
    // The same angle on the next line: tile t of A's T_A tiles is tile floor(t * T_B / T_A) of B's
    // T_B, exactly, so it is the same place round the circle to the whole precision of the shorter
    // line. A shorter line cannot hold every place of a longer one, so going straight back (not
    // having moved) returns you to exactly the tile you left rather than to the nearest one, and
    // through several doors in a row, back through each of them in turn (a stack of doors, which
    // walking along the corridor clears).
    const BigUint here = loop_tile_;
    BigUint there;
    if (!door_back_.empty() && door_back_.back().on_line == li_ && door_back_.back().to_line == to && door_back_.back().on_tile == here)
    {
        there = door_back_.back().to_tile;
        door_back_.pop_back();
    }
    else
    {
        BigUint q, r;
        BigUint::divmod(BigUint::mul(here, all_loops_[to].tiles()), loop_.tiles(), q, r);
        there = q;
        door_back_.push_back(DoorBack{li_, here, to, there});
        if (door_back_.size() > 64) door_back_.erase(door_back_.begin());
    }
    tile_ = TileIndex{false, there};
    set_line(to);
    message(trf("msg.door", {tr(theme().key), tile_label_}));
}

// ---- input events

// Every key and click: anything that goes wrong becomes a message, never the end of the app.
void Hallway::handle(const SDL_Event& e, bool& quit)
{
    try
    {
        handle_event(e, quit);
        // Tailored filters to use (COST, the File Locator), or a picture or melody (CHAT, the Media
        // Player) on a line this hallway does not have: a new hallway, built by the application.
        if (request_ == Request::Tailored || request_ == Request::GoToPicture || request_ == Request::GoToMelody) quit = true;
    }
    catch (const std::exception& ex)
    {
        warn(trf("status.error", {ex.what()}));
    }
}

void Hallway::select_hand_tab(int t)
{
    if (!in_hand_ || t < 0 || t >= hand_tabs()) return;
    if (chat_open_ && t != chat_tab()) close_chat(); // the keys come back to the hallway
    hand_tab_ = t;
    if (hand_tab_ == chat_tab()) open_chat(); // the keys go to its box until Esc
    else if (hand_tab_ == 2)
    {
        const int node = sort_node(*in_hand_);
        GraphMap* g = graph_current();
        if (node >= 0 && g) message(trf("msg.sort.anchor", {std::to_string(node), g->map.nodes[size_t(node)].path, g->title}));
    }
}

bool Hallway::click_hand_tab(const SDL_Event& e)
{
    if (!in_hand_ || e.type != SDL_EVENT_MOUSE_BUTTON_DOWN || e.button.button != SDL_BUTTON_LEFT) return false;
    if (SDL_GetWindowRelativeMouseMode(window_)) return false; // a captured mouse has no place on the page
    // In the renderer's coordinates, as the tabs were drawn.
    SDL_FPoint at{e.button.x, e.button.y};
    SDL_RenderCoordinatesFromWindow(r_, e.button.x, e.button.y, &at.x, &at.y);
    for (size_t t = 0; t < hand_tab_rects_.size(); ++t)
        if (SDL_PointInRectFloat(&at, &hand_tab_rects_[t]))
        {
            if (int(t) != hand_tab_) select_hand_tab(int(t));
            return true;
        }
    return false;
}

void Hallway::handle_event(const SDL_Event& e, bool& quit)
{
    if (e.type == SDL_EVENT_QUIT) quit = true;
    if (view_open_) // over everything: it is the thing in your hands, larger
    {
        viewer_event(e, quit);
        return;
    }
    if (chat_open_) // the conversation with the model in hand
    {
        chat_event(e);
        return;
    }
    if (graph_open_)
    {
        graph_event(e);
        return;
    }
    if (locator_.is_open())
    {
        locator_.event(e);
        return;
    }
    if (rings_open_) // over the Media Player
    {
        rings_event(e);
        return;
    }
    if (media_open_) // over the pause menu, like the other tools
    {
        media_event(e, quit);
        return;
    }
    if (nav_open_) // before the pause menu: it may be open over it
    {
        navigator_event(e);
        return;
    }
    if (pause_open_)
    {
        pause_event(e, quit);
        return;
    }
    // The CHAIN tab's keys (Up, Down, Left, Right, N, Delete, Enter, Ctrl+S, Ctrl+O) before walking's.
    if (input_ == Input::None && e.type == SDL_EVENT_KEY_DOWN && in_hand_ && in_hand_->ai && hand_tab_ == chain_tab() && chain_key(e.key)) return;
    if (input_ != Input::None)
    {
        if (e.type == SDL_EVENT_TEXT_INPUT) text_ += e.text.text;
        if (e.type == SDL_EVENT_KEY_DOWN)
        {
            // (the typing keys from the registry; Esc stays fixed, as it is everywhere)
            namespace hk = hallway_keys;
            const std::string key = Keys::get().which({hk::kTypedErase, hk::kTypedPaste, hk::kTypedGo}, e.key.key, e.key.mod);
            if (e.key.key == SDLK_ESCAPE) close_input();
            else if (key == hk::kTypedErase && !text_.empty())
            {
                // Remove one UTF-8 character.
                do text_.pop_back();
                while (!text_.empty() && (static_cast<unsigned char>(text_.back()) & 0xC0) == 0x80);
            }
            else if (key == hk::kTypedPaste)
            {
                if (char* clip = SDL_GetClipboardText()) { text_ += clip; SDL_free(clip); }
            }
            else if (key == hk::kTypedGo)
            {
                const Input which = input_;
                const std::string t = text_;
                close_input();
                if (!t.empty()) which == Input::Warp ? warp(t) : go_to(t);
            }
        }
        return;
    }
    if (e.type == SDL_EVENT_MOUSE_MOTION && SDL_GetWindowRelativeMouseMode(window_))
    {
        // Holding a model, the mouse turns the model instead of you: it is in your hands. On the
        // SORT tab it turns the graph.
        if (in_hand_ && hand_tab_ == 2)
        {
            sort_yaw_ += e.motion.xrel * 0.008f;
            sort_pitch_ = std::clamp(sort_pitch_ + e.motion.yrel * 0.008f * (invert_y_ ? -1.0f : 1.0f), -1.5f, 1.5f);
        }
        else if (in_hand_ && (in_hand_->model || in_hand_->world))
        {
            model_spin_ += e.motion.xrel * 0.008f;
            model_tilt_ = std::clamp(model_tilt_ + e.motion.yrel * 0.008f * (invert_y_ ? -1.0f : 1.0f), -1.5f, 1.5f);
        }
        else if (!in_hand_)
        {
            cam_.yaw += e.motion.xrel * look_;
            cam_.pitch = std::clamp(cam_.pitch - e.motion.yrel * look_ * (invert_y_ ? -1.0f : 1.0f), -1.45f, 1.45f);
        }
    }
    if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
    {
        // A click on a tab goes to it; on the thing in hand opens it in the viewer; anywhere
        // else, as before, it takes the mouse back or puts the thing down.
        if (click_hand_tab(e)) return;
        if (e.button.button == SDL_BUTTON_LEFT && over_hand_view(e)) open_viewer();
        else if (!SDL_GetWindowRelativeMouseMode(window_)) SDL_SetWindowRelativeMouseMode(window_, true);
        else if (e.button.button == SDL_BUTTON_LEFT) take_or_return();
    }
    if (e.type == SDL_EVENT_MOUSE_WHEEL)
    {
        // Touchpads send fractions of a notch: a tile per whole notch, however it arrives.
        // A fast spin goes further (IDEAS 5.5): each notch within 60 ms of the one before, the
        // same way, adds to a run, and every two notches of a run double how far a notch goes, up
        // to 1,024 tiles (about PgUp's 1,000; ] goes further). A pause, or a turn back, starts
        // again from one tile a notch, so a slow turn is as exact as it was.
        wheel_ += e.wheel.y;
        const int notches = int(wheel_);
        if (notches != 0)
        {
            wheel_ -= float(notches);
            const Uint64 now = SDL_GetTicks();
            const int way = notches > 0 ? 1 : -1;
            wheel_run_ = (way == wheel_way_ && now - wheel_at_ <= 60) ? wheel_run_ + std::abs(notches) : 0;
            wheel_way_ = way;
            wheel_at_ = now;
            jump_tiles(int64_t(notches) << std::min(wheel_run_ / 2, 10));
        }
    }
    if (e.type != SDL_EVENT_KEY_DOWN) return;
    // Esc stays fixed, as everywhere: put down what is in your hands first; with nothing in them, pause.
    if (e.key.key == SDLK_ESCAPE)
    {
        if (e.key.repeat) return;
        if (in_hand_) drop_in_hand();
        else open_pause();
        return;
    }
    // The rest from the registry, as set (IDEAS 19.199): whatever you hold's keys, and holding's or empty
    // hands' (N, B, [ and ] do other things holding something). Asked by which() so a key pressed with a
    // modifier more than its chord asks is still that key (Shift held to run, and E), as it always was.
    namespace hk = hallway_keys;
    std::vector<std::string> mine = {hk::kTake, hk::kWarp, hk::kGoTo, hk::kNavigator, hk::kGraph, hk::kOrdering, hk::kZoomOut, hk::kZoomIn, hk::kZoomOutFar, hk::kZoomInFar,
                                     hk::kThousandOn, hk::kThousandBack, hk::kHome, hk::kMouse, hk::kMenu, hk::kQuit};
    if (in_hand_)
        mine.insert(mine.end(), {hk::kNextPage, hk::kPreviousPage, hk::kSpinLeft, hk::kSpinRight, hk::kNextTab, hk::kUpright, hk::kPlay, hk::kNextMap, hk::kPreviousMap,
                                 hk::kAnchor, hk::kSave, hk::kItsFile, hk::kCipher, hk::kTailor, hk::kFurther, hk::kUse, hk::kFavourite, hk::kView});
    else mine.insert(mine.end(), {hk::kTrailNext, hk::kTrailBack, hk::kMillionOn, hk::kMillionBack});
    const std::string k = Keys::get().which(mine, e.key.key, e.key.mod);
    if (k.empty()) return;
    // Held keys repeat only for what is meant to repeat (jumps, zoom, pages); a held E would
    // otherwise take a book and put it back again and again.
    if (e.key.repeat && k != hk::kThousandOn && k != hk::kThousandBack && k != hk::kMillionOn && k != hk::kMillionBack && k != hk::kNextMap && k != hk::kPreviousMap &&
        k != hk::kZoomOut && k != hk::kZoomIn && k != hk::kZoomOutFar && k != hk::kZoomInFar && k != hk::kTrailNext && k != hk::kTrailBack && k != hk::kNextPage &&
        k != hk::kPreviousPage)
        return;
    if (k == hk::kMouse) SDL_SetWindowRelativeMouseMode(window_, !SDL_GetWindowRelativeMouseMode(window_));
    else if (k == hk::kQuit) quit = true;
    else if (k == hk::kTake) take_or_return();
    else if (k == hk::kWarp) open_input(Input::Warp);
    else if (k == hk::kGoTo) open_input(Input::Goto);
    else if (k == hk::kNavigator) open_navigator();
    else if (k == hk::kGraph) open_graph();
    else if (k == hk::kOrdering) cycle_ordering();
    else if (k == hk::kMenu)
    {
        menu_requested_ = true;
        quit = true;
    }
    // A listed item in hand grows a step deeper or goes a step back with the zoom keys, and with N and
    // B as a book's pages turn.
    else if (in_hand_ && in_hand_->listed && on_listed() && (k == hk::kZoomIn || k == hk::kZoomInFar || k == hk::kNextPage)) listed_step(1);
    else if (in_hand_ && in_hand_->listed && on_listed() && (k == hk::kZoomOut || k == hk::kZoomOutFar || k == hk::kPreviousPage)) listed_step(-1);
    else if (k == hk::kZoomOut) zoom_by(-1);
    else if (k == hk::kZoomOutFar) zoom_by(-8);
    else if (k == hk::kZoomIn) zoom_by(1);
    else if (k == hk::kZoomInFar) zoom_by(8);
    else if (k == hk::kNextPage && in_hand_->parts) turn_page(1);
    else if (k == hk::kPreviousPage && in_hand_->parts) turn_page(-1);
    else if (k == hk::kNextPage || k == hk::kTrailNext) step_trail(1); // (holding something without pages: the trail, as before)
    else if (k == hk::kPreviousPage || k == hk::kTrailBack) step_trail(-1);
    else if (k == hk::kSpinLeft)
    {
        if (hand_tab_ == 2) sort_yaw_ -= 0.15f;
        else if (in_hand_->model || in_hand_->world) model_spin_ -= 0.15f;
    }
    else if (k == hk::kSpinRight)
    {
        if (hand_tab_ == 2) sort_yaw_ += 0.15f;
        else if (in_hand_->model || in_hand_->world) model_spin_ += 0.15f;
    }
    // The item page's tabs: the thing itself, what it costs to name it, and where it stands in a map (SORT).
    else if (k == hk::kNextTab) select_hand_tab((hand_tab_ + 1) % hand_tabs());
    else if (k == hk::kUpright)
    {
        if (in_hand_->model || in_hand_->world) { model_spin_ = kModelSpin; model_tilt_ = kModelTilt; }
    }
    else if (k == hk::kPlay)
    {
            if (in_hand_ && !on_books() && line().kind == LineKind::Audio)
            {
                // Through the music player when there is one, which fades the music out under it.
                std::string err;
                if (sieve::is_notes3_symbols(line().space.symbols_id()))
                {
                    // Open-ended notes, made into sound at the set's tempo and played as sound.
                    const uint32_t rate = kSynthRate;
                    std::vector<float> s = render_notes3(sieve::notes3_set_of(line().space.symbols_id()), in_hand_->unit, rate);
                    err = music() ? music()->play_samples(std::move(s), rate) : synth_.play_samples(s, rate);
                }
                else if (sieve::is_pcm_symbols(line().space.symbols_id()))
                {
                    const sieve::PcmFormat f = sieve::pcm_format_of(line().space.symbols_id());
                    err = music() ? music()->play_sound(f, in_hand_->unit) : synth_.play_sound(f, in_hand_->unit);
                }
                else
                {
                    const sieve::NoteSet set = note_set_of(line().space.symbols_id());
                    err = music() ? music()->play_item(set, in_hand_->unit) : synth_.play(set, in_hand_->unit);
                }
                message(err.empty() ? tr("msg.playing") : err);
            }
    }
    else if (k == hk::kThousandOn) jump_tiles(1000);
    else if (k == hk::kThousandBack) jump_tiles(-1000);
    else if (k == hk::kNextMap) graph_select(graph_sel_ + 1); // holding something: the map it is shown against, and V adds to
    else if (k == hk::kPreviousMap) graph_select(graph_sel_ - 1);
    else if (k == hk::kMillionOn) jump_tiles(1000000);
    else if (k == hk::kMillionBack) jump_tiles(-1000000);
    else if (k == hk::kAnchor) graph_add_anchor(*in_hand_);
    else if (k == hk::kSave) save_in_hand();
    else if (k == hk::kItsFile) jump_kind();
    else if (k == hk::kCipher)
    {
            // The Encryption Engine, with the item in hand as its input: its bytes, as F would save them.
            if (in_hand_ && !withheld(*in_hand_))
            {
                try
                {
                    std::string name;
                    std::vector<uint8_t> bytes;
                    if (on_binary() && in_hand_->is_file)
                    {
                        bytes = file_of(*in_hand_);
                        name = binary_file_name(*in_hand_, cli::sha256_hex(bytes));
                    }
                    else bytes = item_file(*in_hand_, name);
                    cipher_item_ = std::make_pair(std::move(bytes), name);
                    request_ = Request::Cipher;
                    quit = true; // the frame loop hands over to the engine, as the pause menu's row does
                }
                catch (const std::exception& ex)
                {
                    warn(trf("msg.jump.failed", {ex.what()}));
                }
            }
    }
    else if (k == hk::kTailor) tailor_in_hand(); // COST: the filters tailored to it (tailoring.cpp)
    else if (k == hk::kFurther)
    {
        if (hand_tab_ == 1) vla_search_further(); // COST: the shortest route searched to more places
    }
    else if (k == hk::kUse)
    {
        if (in_hand_->ai) open_chat(); // the AI line: the CHAT tab (chat.cpp)
        else apply_tailored(quit);
    }
    else if (k == hk::kFavourite) keep_favourite(); // (your personal dimension's favourites: IDEAS 19.190)
    else if (k == hk::kView) open_viewer();
    else if (k == hk::kHome)
    {
        tile_ = TileIndex{};
        rebase();
        face(0);
        drop_in_hand();
        message(tr("msg.home"));
    }
}

void Hallway::turn_page(int dir)
{
    const int n = int(books_->pages());
    if (n == 0) return;
    book_page_ = std::clamp(book_page_ + dir, 0, n - 1);
}

void Hallway::drop_in_hand()
{
    in_hand_.reset();
    model_spin_ = kModelSpin; // the next model taken comes to hand at the resting turn
    model_tilt_ = kModelTilt;
    synth_.stop();
    if (music()) music()->stop_item(); // and the music comes back
}

void Hallway::take_or_return()
{
    if (in_hand_) { drop_in_hand(); return; }
    take_hovered();
}

void Hallway::keep_favourite()
{
    if (!in_hand_) return;
    if (favourites_base_.empty())
    {
        message(tr("fav.not_kept"));
        return;
    }
    Favourite f;
    f.line = kDimensions[li_].id;
    f.space = space_id();
    // Kept by its digits where it is a unit of one line, else by its place (a model, a world, a book);
    // a file and a model's weights are to come.
    // (on a titled line, a model's place is its titled item's: its title and the model together, as
    // positional addresses are, whatever ordering or filters stand now)
    if (in_hand_->model)
    {
        const BigUint content = model_space_->index_of(*in_hand_->model, AddressMode::Positional);
        f.index = (titled_here() ? titled_here()->index_of({{}, in_hand_->title, content}, AddressMode::Positional) : content).to_hex();
    }
    else if (in_hand_->world) f.index = world_space_->index_of(*in_hand_->world, AddressMode::Positional).to_hex();
    else if (in_hand_->parts && books_) f.index = books_->index_of(*in_hand_->parts, AddressMode::Positional).to_hex();
    else if (in_hand_->listed) f.index = in_hand_->listed->to_hex();
    else if (!in_hand_->unit.empty() && !on_binary() && !on_ai()) f.digits = in_hand_->unit;
    else
    {
        message(tr("fav.not_yet"));
        return;
    }
    f.title = title_text(*in_hand_);
    // (a page on a line with no titles is named by its own text, as the status line quotes it; an item of
    // parts, such as a model with a blank title, keeps no page text to quote)
    if (f.title.find_first_not_of(' ') == std::string::npos && f.index.empty() && line().kind == LineKind::Text) f.title = utf8_encode(line().space.text_of(in_hand_->unit));
    while (!f.title.empty() && f.title.back() == ' ') f.title.pop_back();
    f.sha = favourite_sha(f.space, f.digits, f.index);
    const auto list = favourites_list_of(favourites_base_ / "worlds" / "personal.world");
    std::string why;
    if (!save_favourite(favourites_base_, f, why))
    {
        warn(trf("fav.unwritable", {why}));
        return;
    }
    if (add_to_dimension(list, f.sha, why))
    {
        save_favourite_picture(f.sha);
        message(trf("fav.kept", {f.title.empty() ? f.sha.substr(0, 12) : f.title}));
    }
    else if (!why.empty()) warn(trf("fav.unwritable", {why}));
    else
    {
        remove_from_dimension(list, f.sha);
        message(trf("fav.removed", {f.title.empty() ? f.sha.substr(0, 12) : f.title}));
    }
}

void Hallway::open_favourite(const Favourite& f)
{
    if (f.space != space_id())
    {
        message(trf("fav.other_shape", {f.line, f.space}));
        return;
    }
    if (f.index.empty()) go_to_unit(f.digits, true);
    else
    {
        // An item of parts: found by its place, then shown in this line's ordering.
        const BigUint at = BigUint::from_hex(f.index);
        if (effective_mode() == FilterMode::Compact)
        {
            message(tr("fav.compact")); // (its place among the survivors is another matter: to come)
            return;
        }
        if (on_models())
            place(titled_here() ? titled_here()->index_of(titled_here()->parts_at(at, AddressMode::Positional), mode_)
                                : model_space_->index_of(model_space_->parts_at(at, AddressMode::Positional), mode_),
                  true);
        else if (on_worlds()) place(world_space_->index_of(world_space_->parts_at(at, AddressMode::Positional), mode_), true);
        else if (books_ && on_books()) go_to_book(books_->parts_at(at, AddressMode::Positional), true);
        else if (on_listed()) place(at, true);
    }
    if (in_hand_)
    {
        hand_tab_ = 0;
        save_favourite_picture(f.sha); // (drawn again as this hallway draws it now)
        open_viewer(); // (read in its own viewer at once, as a visitor does: IDEAS 19.192)
    }
}

// The picture on the item in hand, as this hallway draws it on its shelf (its line's settings as they
// are now), kept beside its favourite as favourites/SHA.png: your dimension draws it on the item's
// front (Edward's testing, 14 November 2026: "it doesn't render its imagery"). An item with no
// picture (a file) keeps none.
void Hallway::save_favourite_picture(const std::string& sha)
{
    if (!in_hand_ || favourites_base_.empty()) return;
    const Painter paint = face_painter(*in_hand_);
    if (!paint) return;
    const double aspect = double(face_rect().aspect());
    const int w = 128, h = std::clamp(int(std::lround(double(w) * aspect)), 8, 512);
    std::vector<uint32_t> px;
    paint(px, w, h);
    if (px.size() < size_t(w) * size_t(h)) return;
    std::vector<Rgb> rgb(size_t(w) * size_t(h));
    for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = Rgb{uint8_t(px[i] >> 16), uint8_t(px[i] >> 8), uint8_t(px[i])};
    try
    {
        std::filesystem::create_directories(favourites_base_ / "favourites");
        cli::write_png(sieve::u8(favourites_base_ / "favourites" / (sha + ".png")), uint32_t(w), uint32_t(h), rgb, 1);
    }
    catch (const std::exception&) {} // (no picture kept: the item is drawn plain)
}

void Hallway::take_hovered()
{
    if (!hover_) return;
    const Book& b = book(hover_->tile, hover_->slot());
    if (b.empty) return;
    if (withheld(b))
    {
        message(tr("vault.withheld"));
        return;
    }
    in_hand_ = b;
    hand_tab_ = 0;
    book_page_ = 0;
    TileIndex t = tile_;
    t += hover_->tile;
    in_hand_where_ = trf("hand.where", {short_big(t.magnitude, t.negative), std::to_string(hover_->slot())});
}

void Hallway::open_input(Input which)
{
    input_ = which;
    text_.clear();
    SDL_StartTextInput(window_);
}

void Hallway::close_input()
{
    input_ = Input::None;
    SDL_StopTextInput(window_);
}

std::string Hallway::ai_says(const AiSpace& space, const sieve::llm::Tokenizer& tok, const AiSpace::Digits& d, size_t bytes)
{
    sieve::llm::Model model(space.config(), space.tensors_of(d), 1);
    sieve::llm::Sampling s;
    s.temperature = 0.8f;
    s.top_p = 1.0f;
    s.seed = 1;
    sieve::llm::Sampler sampler(s);
    return sieve::llm::continue_text(model, tok, "\n", sampler, bytes);
}

std::string Hallway::printable(const std::string& bytes)
{
    std::string out;
    for (const char ch : bytes)
    {
        const uint8_t c = uint8_t(ch);
        if (c >= 0x20 && c < 0x7F) out.push_back(ch);
        else out += "\xc2\xb7"; // a middle dot
    }
    return out;
}

// One-line summary of where you are (for scripted walks and testing).
std::string Hallway::status()
{
    const Book& first = book(0, 0);
    std::string where = std::string(theme().name) + " line, " + ordering_name();
    if (guided_on()) where += " zoom " + std::to_string(zoom_);
    where += ", " + filter_status() + ", tile " + tile_label_ + ", x " + std::to_string(cam_.pos.x) + ", ";
    if (first.empty) where += "first slot empty (padding)";
    else
    {
        where += percent(first.fraction) + " along (" + percent(1.0 - first.fraction) + " to go), first book " + short_hex_of(first);
        if (first.parts) where += " \"" + ascii(utf8_encode(line().space.text_of(first.parts->title))) + "\"";
        else if (first.model)
        {
            const auto fs = model_space_->faces_of(*first.model);
            std::vector<bool> seen(model_space_->vertices(), false);
            uint32_t used = 0, degenerate = 0;
            for (const auto& f : fs)
            {
                seen[f.a] = seen[f.b] = seen[f.c] = true;
                if (f.a == f.b || f.b == f.c || f.a == f.c) ++degenerate;
            }
            for (bool b : seen)
                if (b) ++used;
            where += " " + std::to_string(used) + "/" + std::to_string(model_space_->vertices()) + " vertices used, " +
                     std::to_string(degenerate) + " degenerate faces";
        }
        else if (first.world) where += " " + world_line_summary(*first.world) + " (" + std::to_string(first.world->slots.size()) + " models placed)";
        else if (first.ai) where += " a model that says \"" + printable(ai_says(*ai_space_, *ai_tokenizer_, *first.ai, 24)) + "\"";
        else if (first.is_file) where += " " + file_type(first.head, first.file_size) + " " + binary_preview(first.head, 16, first.file_size);
        else if (first.listed) where += " \"" + ascii(listed_shelf().title(*first.listed)) + "\"";
        else if (line().kind == LineKind::Text) where += " \"" + ascii(utf8_encode(line().space.text_of(first.unit))) + "\"";
        if (first.guided) where += " (" + std::to_string(first.bits) + " bits)";
    }
    if (view_open_) where += ", viewing at " + std::to_string(int(std::lround(view_zoom_ * 100))) + "%";
    return where + (message_.empty() ? "" : "  | " + message_);
}

// ---- drawing
void Hallway::render()
{
    // This frame's allowance for working out the items newly in view (slot_dim_this_frame), the
    // same share of a frame the items' pictures have, starts with the first of them.
    items_until_ = 0;
    // Your eye at 1.6 m, made smaller with you as the hallway grows to fit your character.
    cam_.pos.y = 1.6f / hall_scale_;
    int w = 0, h = 0;
    SDL_GetCurrentRenderOutputSize(r_, &w, &h);
    cam_.update(w, h);
    ++portal_frame_;
    item_save_poll(); // an item F asked to save, once the dialog has said where
    chat_poll();      // the CHAT tab's files to give and cards to save, from its dialogs
    chain_poll();     // the CHAIN tab's chain to open or save, from its dialogs
    vault_ahead();    // your room's files checked by the vault ahead of a look at them
    vault_collect();  // and the verdicts on pictures, from their workers
    const Theme& th = theme();
    SDL_SetRenderDrawColor(r_, th.bg.r, th.bg.g, th.bg.b, 255);
    SDL_RenderClear(r_);
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    // The viewer covers the whole window: the corridor behind it is not drawn until it closes.
    if (view_open_)
    {
        draw_viewer(float(w), float(h));
        return;
    }

    // A listed line under its filters: the items in view judged side by side before any is drawn.
    judge_listed_ahead();
    // Nothing stands on the binary line's shelves, so there is nothing to look at or take.
    {
        const FaceRect& rect = face_rect(); // the item's front as its model has it
        hover_ = pick_book(cam_.pos, cam_.forward(), 0, 5.0f, sizes_vary(), rect.bottom, rect.top);
    }
    if (on_binary() && hover_ && hover_->side == Side::Right) hover_.reset(); // the edge: no shelves there
    if (hover_ && effective_mode() == FilterMode::Hide && !book(hover_->tile, hover_->slot()).passes) hover_.reset();
    if (hover_ && effective_mode() == FilterMode::Excluded && book(hover_->tile, hover_->slot()).passes) hover_.reset();

    const int kBack = view_rooms(), kAhead = kBack; // the View Distance, as far behind as ahead
    // Only tiles that can appear on screen are drawn (usually about half of them).
    const std::unique_ptr<bool[]> visible_rooms(new bool[size_t(kBack + kAhead + 1)]);
    bool* visible = visible_rooms.get();
    for (int t = -kBack; t <= kAhead; ++t)
    {
        const Vec3 shift{0, 0, t * kTile};
        visible[t + kBack] = cam_.box_visible(tile_lo_ + shift, tile_hi_ + shift);
    }
    // Wireframe off: the line's models, where it has them; the rest stays wireframe.
    fps_tris_ = 0;
    const Models* md = real_graphics_ ? &models() : nullptr;
    const bool real_hall = md && md->hallway, real_cases = md && md->bookshelf, real_books = md && md->book,
               real_marker = md && md->marker;
    bool models_drawn = false;
    figures_in_batch_ = false; // (set where the models' image takes your characters)
    if (md && (real_hall || real_cases || real_books || real_marker))
    {
        {
            sieve::cli::timings::Scope timed("hallway.draw.models");
            draw_models(*md, visible, kBack, kAhead, w, h);
        }
        models_drawn = true;
    }
    // The portals are drawn over that image, so they test against its depth (see draw_portal).
    const float* depth = models_drawn ? models_batch_.depth() : nullptr;
    // Doors: solid black. Start lines: checkered, where a loop of this line begins.
    // Far tile first, so a nearer door's black face covers the one behind it.
    std::vector<SDL_Vertex> sign_verts;
    if (door_portals_) begin_portals(w, h);
    for (int t = kAhead; t >= -kBack; --t)
    {
        if (!visible[t + kBack]) continue;
        const float z0 = t * kTile;
        for (float sx : {-1.0f, 1.0f})
        {
            // The binary line has one wall, so it has one door: nothing to draw on the side
            // the floor ends at.
            if (on_binary() && sx == drop_sign()) continue;
            const float x = sx * kHalfWidth;
            const std::vector<Vec3> door = {{x, 0, z0 + kDoorStart}, {x, 0, z0 + kDoorEnd}, {x, kDoorTop, z0 + kDoorEnd}, {x, kDoorTop, z0 + kDoorStart}};
            if (!real_hall) fill(door, SDL_Color{0, 0, 0, 255});
            // A door leads to the next line on the left wall and the previous one on the
            // right (cross()), so each portal takes the colour of the line behind it.
            if (door_portals_)
                draw_portal(door, theme_of(door_to(sx)),
                            depth, models_batch_.width(), models_batch_.height());
            draw_door_sign(sx, z0, sign_verts);
        }
        if (!real_marker && offset_loop_tile(t).is_zero())
        {
            draw_start_line(z0);
            if (all_start(t)) draw_start_line(z0 + 1.0f); // every line starts here: a double flag
        }
    }
    if (door_portals_) flush_portals(); // (every door's noise at once, over the doors as drawn)
    // Every edge, faded towards the background with distance. Padding slots have no book.
    // (The buckets are kept between frames, so their memory is reused.)
    std::vector<std::vector<SDL_FPoint>>& buckets = edge_buckets_;
    buckets.resize(kBuckets);
    for (auto& b : buckets) b.clear();
    // `faint` is the least fade an edge gets (0 = full strength, 1 = background).
    auto add = [&](const Segment& s, float z0, float faint = 0) {
        const auto p = cam_.project_segment({s.a.x, s.a.y, s.a.z + z0}, {s.b.x, s.b.y, s.b.z + z0});
        if (!p) return;
        const float fade = std::clamp(std::max((p->second - 10.0f) / 45.0f, faint), 0.0f, 1.0f);
        auto& b = buckets[size_t(std::min(kBuckets - 1, int(fade * kBuckets)))];
        b.push_back({p->first.first.x, p->first.first.y});
        b.push_back({p->first.second.x, p->first.second.y});
    };
    for (int t = -kBack; t <= kAhead; ++t)
    {
        if (!visible[t + kBack]) continue;
        const float z0 = t * kTile;
        static const std::vector<Segment> none;
        const int b = binary_shelf_;
        const std::vector<Segment>& edges =
            on_binary() ? (real_hall ? (real_cases ? none : bin_case_[b]) : (real_cases ? bin_hall_[b] : bin_tile_[b]))
                        : (real_hall ? (real_cases ? none : case_geometry_) : (real_cases ? hall_geometry_ : tile_geometry_));
        for (const Segment& s : edges) add(s, z0);
        // The binary line's open side: the short wall on the last edge of the floor. Under
        // Wireframe off it is a solid model instead (draw_models), so it is not drawn twice.
        if (on_binary() && !real_hall)
            for (const Segment& s : edge_geometry_[b]) add(s, z0);
        const uint32_t books = real_books ? 0 : books_in_tile(t);
        for (uint32_t k = 0; k < books; ++k)
        {
            // Mark and the vault dim an item; Hide and Excluded leave it out.
            const std::optional<float> dim = slot_dim_this_frame(t, k);
            if (!dim) continue;
            for (const Segment& s : book_geometry_[sizes_vary()][k]) add(s, z0, *dim);
        }
    }
    // The binary line: the rain falling off its edge. Only there -- the other six lines are
    // bounded by it, they do not contain it.
    if (on_binary()) draw_binary_edge(visible, kBack, kAhead, real_hall);
    // The pictures on the items' fronts, on every line that has them (item_faces.cpp).
    {
        sieve::cli::timings::Scope timed("hallway.draw.faces");
        draw_item_faces(visible, kBack, kAhead);
    }
    // Your character, beside you (IDEAS 19.148).
    if (character_ || !personal_.empty()) draw_character(th.edge);
    // The item you are looking at, tinted in the line's edge colour. After the pictures, or a
    // picture covering the whole front hides it (every line but models, whose picture leaves
    // the front uncovered), and over the picture's own rectangle (faces.ini), which is the
    // item's front as its model has it: an audio item is shorter than the slot.
    if (hover_ && !book(hover_->tile, hover_->slot()).empty)
    {
        const FaceRect& rect = face_rect();
        Vec3 f[4];
        picture_face(float(hover_->tile) * kTile, hover_->side, hover_->row, hover_->col, rect.bottom, rect.top,
                     rect.half_width, f, sizes_vary());
        // A line with black edges (books) would only darken it, which hardly shows on a dark
        // cover: there the tint is white.
        SDL_Color c = th.edge;
        if (int(c.r) * 3 + int(c.g) * 6 + int(c.b) < 600) c = SDL_Color{255, 255, 255, 255};
        // The shimmer (IDEAS 5.6): the tint breathes between 85 and 135 over 1.6 s, and a brighter
        // band, leaning like light on glass, sweeps across the front from left to right every
        // 1.6 s, so the item you can take is plain at a glance.
        const float t = float(SDL_GetTicks() % 1600) / 1600.0f;
        c.a = Uint8(110.0f + 25.0f * std::sin(t * 6.2831853f));
        fill({f[0], f[1], f[2], f[3]}, c);
        const auto along = [](Vec3 a, Vec3 b, float u) { return a + (b - a) * std::clamp(u, 0.0f, 1.0f); };
        const float u = t * 1.5f - 0.3f, band = 0.16f, lean = 0.12f; // from just before the left edge to past the right
        SDL_Color s = c;
        s.a = 70;
        if (u + lean + band > 0 && u < 1)
            fill({along(f[0], f[1], u + lean), along(f[0], f[1], u + lean + band), along(f[3], f[2], u + band), along(f[3], f[2], u)}, s);
    }
    if (edge_glow_ && !md) draw_glow(buckets);
    for (int i = 0; i < kBuckets; ++i)
    {
        const SDL_Color c = mix(th.edge, th.bg, float(i) / kBuckets);
        SDL_SetRenderDrawColor(r_, c.r, c.g, c.b, 255);
        const auto& b = buckets[size_t(i)];
        for (size_t k = 0; k + 1 < b.size(); k += 2) SDL_RenderLine(r_, b[k].x, b[k].y, b[k + 1].x, b[k + 1].y);
    }
    draw_hud(w, h);
}

// ---- The models (Wireframe off)
const char* Hallway::media_name(Media m) { return kDimensions[line_of(m)].id; }

// The current line's models, loaded the first time they are needed.
const Hallway::Models& Hallway::models()
{
    Models& m = models_[li_];
    if (m.detail != object_detail_version()) m = Models{}; // (another detail chosen since)
    if (!m.loaded)
    {
        m.detail = object_detail_version();
        const std::string medium = kDimensions[li_].id; // <model>-<id>.obj, else the template
        m.hallway = load_model("hallway", medium);
        m.bookshelf = load_model("bookshelf", medium);
        m.book = load_model("book", medium);
        if (m.book) m.book_far = facing_x(*m.book);
        m.marker = load_model("marker", medium);
        if (li_ == kBinaryLine) m.edge = load_model("edge", "binary");
        if (li_ == kBinaryLine && m.hallway && !m.edge)
            for (int k = 0; k < 2; ++k)
            {
                const float sign = k == 0 ? 1.0f : -1.0f;
                m.half[k] = half_x(*m.hallway, sign, kHalfWidth - 0.3f);
                const float x = sign * kEdgeRail;
                m.rail[k] = box_mesh({std::min(x, x - sign * 0.12f), 0, 0},
                                     {std::max(x, x - sign * 0.12f), kEdgeRailTop, kTile}, kRailColour);
            }
        m.loaded = true;
        std::cerr << "models for the " << medium << " line:"; // (drawn with Wireframe off)
        for (const auto& [name, mesh] : {std::pair{"hallway", li_ == kBinaryLine && m.edge ? m.edge : m.hallway}, {"bookshelf", m.bookshelf},
                                         {"book", m.book}, {"marker", m.marker}})
            std::cerr << " " << name << "=" << (mesh ? std::filesystem::path(mesh->source).filename().string() : std::string("wireframe"));
        std::cerr << "\n";
    }
    return m;
}

// Every visible tile's models, drawn with a depth buffer (see MeshBatch in mesh.hpp).
void Hallway::draw_models(const Models& md, const bool* visible, int back, int ahead, int w, int h)
{
    const Theme& th = theme();
    models_batch_.begin(cam_, th.bg, w, h);
    const bool varied = sizes_vary();
    for (int t = -back; t <= ahead; ++t)
    {
        if (!visible[t + back]) continue;
        const float z0 = float(t) * kTile;
        // The binary line is the same tile of corridor with one side taken out, and a short
        // wall standing where it went. Everything else about it is an ordinary tile.
        const int bs = binary_shelf_;
        if (on_binary() && md.edge) models_batch_.add(*md.edge, {{0, 0, z0}, 1.0f, 1.0f, bs == 1});
        else if (on_binary() && md.half[bs]) models_batch_.add(*md.half[bs], {{0, 0, z0}});
        else if (md.hallway) models_batch_.add(*md.hallway, {{0, 0, z0}});
        if (on_binary() && md.rail[bs]) models_batch_.add(*md.rail[bs], {{0, 0, z0}});
        if (md.marker && offset_loop_tile(t).is_zero())
        {
            // Pulled a little nearer than the floor it lies on, so the floor never shows through.
            Placement at{{0, 0, z0}};
            at.depth_bias = 0.002f;
            models_batch_.add(*md.marker, at);
            at.offset.z += 1.0f; // every line starts here: a second strip
            if (all_start(t)) models_batch_.add(*md.marker, at);
        }
        // Tiles more than one away from the camera's are far enough for the simpler models.
        const bool near = t >= -1 && t <= 1;
        if (md.bookshelf)
        {
            // One wall, one bookcase, on the binary line; both walls everywhere else.
            if (!on_binary() || bs == 0) models_batch_.add(*md.bookshelf, {{0, 0, z0}});
            if (!on_binary() || bs == 1) models_batch_.add(*md.bookshelf, {{0, 0, z0}, 1.0f, 1.0f, true});
        }
        if (!md.book) continue;
        // As voxels or panes, if Object Drawing says so (IDEAS 19.312): the shelves' items alone, the
        // corridor and its cases being what you stand inside.
        const int as = object_drawing();
        const Mesh& book_mesh = as == kObjectVoxels ? blocks_of(*md.book) : near ? *md.book : *md.book_far;
        const uint32_t books = books_in_tile(t);
        for (uint32_t k = 0; k < books; ++k)
        {
            const BookSlot b = BookSlot::of(0, k);
            const float y0 = kRowTop - float(b.row + 1) * kRowHeight + 0.02f;
            const float zc = z0 + float(b.col) * book_pitch() + book_pitch() * 0.5f;
            const bool right = b.side == Side::Right;
            const float sx = right ? 1.0f : -1.0f;
            // Skip books that cannot be on screen (their slot's box). This comes before the item
            // is worked out, so that a tile coming into view builds only the items you can see
            // rather than all of them in one frame.
            if (!cam_.box_visible({right ? kCaseFront - 0.4f : -kHalfWidth, y0, zc - book_pitch() * 0.5f},
                                  {right ? kHalfWidth : -kCaseFront + 0.4f, y0 + 0.55f, zc + book_pitch() * 0.5f}))
                continue;
            // Mark and the vault dim an item; Hide and Excluded leave it out.
            const std::optional<float> dim = slot_dim_this_frame(t, k);
            if (!dim) continue;
            // Everything on a shelf is scaled to its slot, keeping its proportions, so more
            // to a tile means smaller items rather than squashed ones. On top of that, pages,
            // pictures and books take their slot's own height, where records and tapes do not
            // -- a record is one size whatever else changes (world.hpp: media_sizes_vary).
            const float tall = varied ? book_height(b.row, b.col, true) / (kUniformBookHeight * shelf_scale()) : 1.0f;
            const Placement at{{sx * kCaseFront, y0, zc}, shelf_scale(), tall, right, *dim};
            const float away = cam_.to_camera(at.offset).z;
            if (as == kObjectPanes || (as == kObjectPanesFar && pane_far(panes_of(*md.book).radius() * at.scale, away, cam_.focal())))
                if (models_batch_.add_as_pane(*md.book, at)) continue;
            models_batch_.add(book_mesh, at);
        }
    }
    // Your characters, in the same image (their spheres and bones depth-tested against everything here).
    figures_in_batch_ = character_ || !personal_.empty();
    if (figures_in_batch_) draw_character(th.edge, &models_batch_);
    models_batch_.draw(r_);
    fps_tris_ = models_batch_.drawn();
}

// Geometry Edge Glow: under each edge, a soft band in the edge's colour that fades to nothing
// on both sides, in two layers (wide and faint, narrow and brighter). Ordinary alpha blending,
// so it brightens light edges on dark lines and darkens dark edges on light ones (books).
// Far edges, already faded towards the background, get a thinner and fainter glow. All of it
// is drawn in a few batched calls, one per distance bucket.
void Hallway::draw_glow(const std::vector<std::vector<SDL_FPoint>>& buckets)
{
    const Theme& th = theme();
    const int n = int(buckets.size());
    std::vector<SDL_Vertex> v;
    std::vector<int> idx;
    for (int i = 0; i < n; ++i)
    {
        const auto& b = buckets[size_t(i)];
        if (b.empty()) continue;
        const float near = 1.0f - float(i) / float(n);
        const SDL_Color c = mix(th.edge, th.bg, float(i) / float(n));
        v.clear();
        idx.clear();
        v.reserve(b.size() * 6);
        idx.reserve(b.size() * 12);
        for (const auto& [width, alpha] : {std::pair{10.0f, 0.22f}, std::pair{4.0f, 0.45f}})
        {
            const float w = width * (0.35f + 0.65f * near);
            const SDL_FColor core{c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, alpha * (0.4f + 0.6f * near)};
            const SDL_FColor clear{core.r, core.g, core.b, 0.0f};
            for (size_t k = 0; k + 1 < b.size(); k += 2)
            {
                const SDL_FPoint a = b[k], e = b[k + 1];
                float dx = e.x - a.x, dy = e.y - a.y;
                const float len = std::sqrt(dx * dx + dy * dy);
                if (len < 0.5f) continue;
                dx /= len;
                dy /= len;
                // The band runs a little past each end, so corners glow too.
                const SDL_FPoint a2{a.x - dx * w * 0.5f, a.y - dy * w * 0.5f}, e2{e.x + dx * w * 0.5f, e.y + dy * w * 0.5f};
                const float nx = -dy * w, ny = dx * w;
                const int base = int(v.size());
                v.push_back({{a2.x + nx, a2.y + ny}, clear, {0, 0}});
                v.push_back({{e2.x + nx, e2.y + ny}, clear, {0, 0}});
                v.push_back({{a2.x, a2.y}, core, {0, 0}});
                v.push_back({{e2.x, e2.y}, core, {0, 0}});
                v.push_back({{a2.x - nx, a2.y - ny}, clear, {0, 0}});
                v.push_back({{e2.x - nx, e2.y - ny}, clear, {0, 0}});
                for (int t : {0, 1, 2, 1, 3, 2, 2, 3, 4, 3, 5, 4}) idx.push_back(base + t);
            }
        }
        if (!v.empty()) SDL_RenderGeometry(r_, nullptr, v.data(), int(v.size()), idx.data(), int(idx.size()));
    }
}

// A checkered strip across the floor at z0: the start (and end) of a loop of the current line.
// Where every line starts together there are two strips, a metre apart.
void Hallway::draw_start_line(float z0)
{
    const Theme& th = theme();
    constexpr int kSquares = 16;
    const float sq = 2 * kHalfWidth / kSquares;
    for (int row = 0; row < 2; ++row)
        for (int i = 0; i < kSquares; ++i)
        {
            const SDL_Color c = (i + row) % 2 ? th.bg : th.edge;
            const float x0 = -kHalfWidth + i * sq, x1 = x0 + sq;
            const float za = z0 - sq + row * sq, zb = za + sq;
            fill({{x0, 0.001f, za}, {x1, 0.001f, za}, {x1, 0.001f, zb}, {x0, 0.001f, zb}}, c);
        }
}

// The hallway's scale from your character's size (IDEAS 19.153): the doors are 1.2 m wide and 2.2 m
// high; with a tenth spare each way, a character taller or wider than that has the hallway grown to
// fit it, as many times as it takes, at most max_scale_.
void Hallway::set_character(std::optional<sieve::Character> c)
{
    character_ = std::move(c);
    hall_scale_ = 1;
    character_fits_ = true;
    if (!character_ || character_->spheres.empty()) return;
    int32_t low, high, ex, ey, ez;
    character_->vertical(low, high);
    character_->extent(ex, ey, ez);
    const float metre = float(sieve::kCharacterUnitsPerMetre);
    const float tall = float(high - low) / metre, wide = 2.0f * float(std::max(ex, ez)) / metre;
    const float need = std::max({1.0f, tall / (kDoorTop * 0.9f), wide / ((kDoorEnd - kDoorStart) * 0.9f)});
    hall_scale_ = std::min(need, max_scale_);
    character_fits_ = need <= max_scale_;
}

// A character standing in the hallway (your personal dimension's; yours is where you are, not drawn): its lowest sphere on
// the floor, at its own size (4096 units a metre) seen through the hallway's scale, facing along the
// corridor; its bones as
// lines and each sphere as a ring facing you, in the line's edge colour (the head lighter).
const sieve::Animation* Hallway::action_animation()
{
    const sieve::Action a = action_forced_ >= 0 ? sieve::Action(action_forced_) : action_now_;
    const std::string& id = actions_->of(a);
    for (size_t k = 0; k < action_anims_.size(); ++k)
        if (action_ids_[k] == id && character_ && sieve::animation_fits(*character_, action_anims_[k])) return &action_anims_[k];
    // None for it: it stands at rest, and you are told once (with how to give it one).
    if (!(action_said_ & (1u << unsigned(a))))
    {
        action_said_ |= 1u << unsigned(a);
        message(trf("msg.no_action_animation", {sieve::action_name(a)}));
    }
    return nullptr;
}

std::string Hallway::action_line() const
{
    const sieve::Action a = action_forced_ >= 0 ? sieve::Action(action_forced_) : action_now_;
    if (!actions_) return std::string(sieve::action_name(a)) + ": (no map: its one animation)";
    const std::string& id = actions_->of(a);
    for (size_t k = 0; k < action_anims_.size(); ++k)
        if (action_ids_[k] == id && character_ && sieve::animation_fits(*character_, action_anims_[k])) return std::string(sieve::action_name(a)) + ": " + id;
    return std::string(sieve::action_name(a)) + ": none";
}

std::string Hallway::drawing_report() const { return character_drawing_report(char_drawing_, real_graphics_, figure_tris_, voxels_, figure_unjoined_); }

void Hallway::draw_character(SDL_Color edge, MeshBatch* into)
{
    // The animation it plays: its action's, where it has a map of actions (IDEAS 19.186), else its one.
    const sieve::Animation* playing = actions_ ? action_animation() : animation_ ? &*animation_ : nullptr;
    // Your character is you (Edward, 14 November 2026: "it shouldn't be visible at all as it is me or
    // rather that is to say it shouldn't be visible to me, perhaps its arms might under certain
    // conditions"): it stands where you stand, so it is not drawn; it still plays its actions (the frame
    // kept, for when the camera is at its head and its arms can show) and still sets the hallway's scale.
    // (Until 14 November it walked a little ahead and to the right, IDEAS 19.148.)
    if (character_ && playing)
    {
        // In this frame of its animation (IDEAS 19.170).
        animation_shown_ = animation_frame_ >= 0 ? uint32_t(animation_frame_) : uint32_t(SDL_GetTicks() * sieve::kAnimationRate / 1000);
        animation_shown_ %= std::max<uint32_t>(1, playing->frames);
    }
    // Your personal dimension (IDEAS 19.152): your stored characters ahead along the corridor on the
    // other side, a short line of their own, a little dimmer (at most eight drawn).
    const SDL_Color dim{Uint8(edge.r * 0.7f), Uint8(edge.g * 0.7f), Uint8(edge.b * 0.7f), 255};
    if (into) figure_tris_ = figure_unjoined_ = 0; // (counted afresh each frame the renderer draws them)
    if (into) skins_kept_for(std::min<size_t>(personal_.size(), 8));
    for (size_t i = 0; i < personal_.size() && i < 8; ++i) draw_figure(personal_[i], dim, int(i) + 1, nullptr, nullptr, into);
}

// One character standing in the hallway: `place` 1, 2, ... are your personal dimension's, ahead and to
// your left, one after another along the corridor. (Place 0, ahead and to your right, was your own
// until 14 November 2026; yours is no longer drawn, so nothing passes 0 now.)
void Hallway::draw_figure(const sieve::Character& c, SDL_Color edge, int place, const sieve::Character* rest, const std::vector<std::array<double, 9>>* turns, MeshBatch* into)
{
    if (c.spheres.empty()) return;
    // Where it stands and how far aside: from its rest pose (when it is moving), so its feet and its
    // place in the corridor hold still while it moves.
    const sieve::Character& r = rest ? *rest : c;
    int32_t low, high, ex, ey, ez;
    r.vertical(low, high);
    r.extent(ex, ey, ez);
    // Its own size, in the hallway as you see it (the hallway grown by hall_scale_ is you made smaller).
    const float scale = 1.0f / (float(sieve::kCharacterUnitsPerMetre) * hall_scale_);
    // Along the corridor, whichever way along it you face, ahead of you and aside (place 1 on: to that
    // way's left), kept off the shelves, so it walks with you down the hall whatever you look at.
    const float fz = cam_.forward().z >= 0 ? 1.0f : -1.0f;
    const Vec3 f{0, 0, fz}, right{fz, 0, 0}; // (looking along +z, your right is +x)
    // Far enough ahead and aside that it never stands where you do: its own half-size plus a margin.
    const float half = float(std::max(ex, ez)) * scale;
    const float lo = -kHalfWidth + 0.2f + half, hi = kHalfWidth - 0.2f - half;
    const float aside = place == 0 ? fz * (0.4f + half) : -fz * (0.6f + half);
    const float side = lo < hi ? std::clamp(cam_.pos.x + aside, lo, hi) : 0.0f; // (wider than the hall: down its middle)
    const float ahead = place == 0 ? 1.2f + 2.0f * half : 2.0f + 1.6f * float(place) + 2.0f * half;
    const Vec3 base{side, 0, cam_.pos.z + fz * ahead};
    auto world = [&](const sieve::Sphere& p) {
        return base + right * (float(p.x) * scale) + Vec3{0, float(p.y - low) * scale, 0} + f * (-float(p.z) * scale);
    };
    auto line = [&](Vec3 a, Vec3 b) {
        if (const auto s = cam_.project_segment(a, b)) SDL_RenderLine(r_, s->first.first.x, s->first.first.y, s->first.second.x, s->first.second.y);
    };
    if (into)
    {
        // Wireframe off: its bones and spheres given to the models' renderer, each sphere a sphere (its
        // depth at every pixel), lit from the upper left as the Character Creator draws it, the head warmer.
        auto argb = [](int r, int g, int b) { return 0xFF000000u | uint32_t(std::clamp(r, 0, 255)) << 16 | uint32_t(std::clamp(g, 0, 255)) << 8 | uint32_t(std::clamp(b, 0, 255)); };
        for (const sieve::Sphere& p : c.spheres)
            if (p.parent >= 0) into->add_edge(world(p), world(c.spheres[size_t(p.parent)]), argb(int(edge.r * 0.6f), int(edge.g * 0.6f), int(edge.b * 0.6f)));
        // Drawn as [character] drawing says, every space's one setting (IDEAS 19.214; shaded by default,
        // as it always was here): a point of its own placed as world() places its spheres.
        CharacterPlacing at;
        at.metres = scale;
        at.point = [&](float x, float y, float z) { return base + right * (x * scale) + Vec3{0, (y - float(low)) * scale, 0} + f * (-z * scale); };
        at.direction = [&](float x, float y, float z) { return right * x + Vec3{0, y, 0} + f * (-z); };
        figure_tris_ += add_character_drawing(*into, cam_, char_drawing_, c.spheres, voxels_.cell(r), at, [&](const sieve::Sphere& p) {
            MeshBatch::SphereLook look;
            look.style = MeshBatch::SphereLook::Style::Shaded;
            look.ambient = 0.3f;
            look.min_radius = 1.0f;
            look.argb = p.kind == sieve::Sphere::Head ? argb(edge.r + 90, edge.g + 90, edge.b + 60) : argb(edge.r, edge.g, edge.b);
            return look;
        }, voxels_, &figure_unjoined_);
        return;
    }
    // (with Wireframe off, the bones and spheres are in the models' image already: only what it holds)
    const bool in_batch = figures_in_batch_;
    SDL_SetRenderDrawColor(r_, Uint8(edge.r * 0.6f), Uint8(edge.g * 0.6f), Uint8(edge.b * 0.6f), 255);
    if (!in_batch)
        for (const sieve::Sphere& p : c.spheres)
            if (p.parent >= 0) line(world(p), world(c.spheres[size_t(p.parent)]));
    // The models held in spheres (sieve-character-v2), each a wireframe filling its sphere.
    SDL_SetRenderDrawColor(r_, Uint8(std::min(255, edge.r / 2 + 120)), Uint8(std::min(255, edge.g / 2 + 128)), Uint8(std::min(255, edge.b / 2 + 80)), 255);
    for (const auto& [i, hex] : c.holds)
    {
        const sieve::Sphere& p = c.spheres[i];
        const Vec3 o = world(p);
        const float rad = float(p.r) * scale;
        const std::array<double, 9>* t = turns && i < turns->size() ? &(*turns)[i] : nullptr; // (turned with its sphere)
        for (const sieve::HeldEdge& e : sieve::held_model_edges(hex))
        {
            const auto a = sieve::turned(t, e.a), b = sieve::turned(t, e.b);
            line(o + right * (a[0] * rad) + Vec3{0, a[1] * rad, 0} + f * (-a[2] * rad), o + right * (b[0] * rad) + Vec3{0, b[1] * rad, 0} + f * (-b[2] * rad));
        }
    }
    if (in_batch) return;
    // Rings facing the camera: in the plane of its right and up.
    const Vec3 cf = cam_.forward(), cr = normalize(hallway::cross(cf, Vec3{0, 1, 0})), cu = hallway::cross(cr, cf); // (hallway::cross: the vector one, not walking through a door)
    constexpr int kSegs = 20;
    for (const sieve::Sphere& p : c.spheres)
    {
        const bool head = p.kind == sieve::Sphere::Head;
        if (head) SDL_SetRenderDrawColor(r_, Uint8(std::min(255, edge.r + 90)), Uint8(std::min(255, edge.g + 90)), Uint8(std::min(255, edge.b + 60)), 255);
        else SDL_SetRenderDrawColor(r_, edge.r, edge.g, edge.b, 255);
        const Vec3 o = world(p);
        const float rad = float(p.r) * scale;
        for (int k = 0; k < kSegs; ++k)
        {
            const float a0 = 6.2831853f * float(k) / kSegs, a1 = 6.2831853f * float(k + 1) / kSegs;
            line(o + cr * (rad * std::cos(a0)) + cu * (rad * std::sin(a0)), o + cr * (rad * std::cos(a1)) + cu * (rad * std::sin(a1)));
        }
    }
}

void Hallway::fill(const std::vector<Vec3>& quad, SDL_Color c)
{
    const auto pts = cam_.project_polygon(quad);
    if (pts.size() < 3) return;
    std::vector<SDL_Vertex> v;
    const SDL_FColor fc{c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f};
    for (size_t i = 1; i + 1 < pts.size(); ++i)
        for (size_t k : {size_t(0), i, i + 1}) v.push_back({{pts[k].x, pts[k].y}, fc, {0, 0}});
    SDL_RenderGeometry(r_, nullptr, v.data(), int(v.size()), nullptr, 0);
}

// One crate's image on its front face. The quad is split into a grid and every grid point is
// projected, so the picture keeps its perspective instead of skewing across two triangles.
void Hallway::draw_face_image(SDL_Texture* tex, const Vec3 quad[4], std::vector<SDL_Vertex>& verts, float uu0,
                     float uu1)
{
    // SDL draws a textured triangle with the texture spread evenly across it on the screen
    // (affine), not with perspective, so a picture drawn as two triangles bends as you move round
    // it: close up, and looking along the face, the far half is squeezed and the near half
    // stretched, and the bend follows the camera. The cure is to cut the face into cells small
    // enough that each is nearly flat to the eye, placing every cell corner by the true
    // projection. How many cells that takes depends on how much the depth changes across the face
    // (the ratio of its farthest corner to its nearest) and on how large it is on screen, so a
    // picture across the corridor stays a handful of triangles and one at your nose gets many.
    Vec3 corner[4];
    float zmin = 1e30f, zmax = 0;
    for (int i = 0; i < 4; ++i)
    {
        corner[i] = cam_.to_camera(quad[i]);
        if (corner[i].z < cam_.near_z + 0.01f) return; // partly behind you: leave it be
        zmin = std::min(zmin, corner[i].z);
        zmax = std::max(zmax, corner[i].z);
    }
    Point2 c2[4];
    for (int i = 0; i < 4; ++i) c2[i] = cam_.project_camera(corner[i]);
    float extent = 0;
    for (int i = 0; i < 4; ++i)
        extent = std::max(extent, std::max(std::abs(c2[i].x - c2[(i + 2) % 4].x), std::abs(c2[i].y - c2[(i + 2) % 4].y)));
    // About 2% of depth change per cell hides the bend; so does a cell of 48 pixels or less.
    const int by_depth = int(std::ceil((zmax / zmin - 1.0f) / 0.02f));
    const int by_size = int(std::ceil(extent / 48.0f));
    const int n = std::clamp(std::max(by_depth, by_size), 2, 32);
    grid_.resize(size_t(n + 1) * size_t(n + 1));
    for (int i = 0; i <= n; ++i)
        for (int j = 0; j <= n; ++j)
        {
            const float u = float(j) / float(n), v = float(i) / float(n);
            // Bilinear in camera space, then projected: exact perspective at every grid point.
            const Vec3 top = corner[0] + (corner[1] - corner[0]) * u;
            const Vec3 bot = corner[3] + (corner[2] - corner[3]) * u;
            grid_[size_t(i) * size_t(n + 1) + size_t(j)] = cam_.project_camera(top + (bot - top) * v);
        }
    const SDL_FColor white{1, 1, 1, 1};
    verts.clear();
    auto at = [&](int i, int j) { return grid_[size_t(i) * size_t(n + 1) + size_t(j)]; };
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j)
        {
            const float u0 = uu0 + (uu1 - uu0) * float(j) / float(n);
            const float u1 = uu0 + (uu1 - uu0) * float(j + 1) / float(n);
            const float v0 = float(i) / float(n), v1 = float(i + 1) / float(n);
            const Point2 pa = at(i, j), pb = at(i, j + 1), pc = at(i + 1, j + 1), pd = at(i + 1, j);
            const SDL_Vertex a{{pa.x, pa.y}, white, {u0, v0}};
            const SDL_Vertex b{{pb.x, pb.y}, white, {u1, v0}};
            const SDL_Vertex c{{pc.x, pc.y}, white, {u1, v1}};
            const SDL_Vertex d{{pd.x, pd.y}, white, {u0, v1}};
            for (const SDL_Vertex& vx : {a, b, c, a, c, d}) verts.push_back(vx);
        }
    SDL_RenderGeometry(r_, tex, verts.data(), int(verts.size()), nullptr, 0);
}

Hallway::~Hallway()
{
    stop_tailoring(); // stopped at its next setting tried
    if (vla_thread_.joinable()) vla_thread_.join(); // a unit's shortest route: seconds at most
    stop_vault_ahead();
    stop_vault_pictures(); // before the lines they read from go
    locator_.stop();
    stop_graph();
    stop_face_workers(); // before the model space they read from goes
    release_textures();
}

// Frees textures that belong to the renderer; call before destroying it.
void Hallway::release_textures()
{
    chat_clear_thumbs();
    models_batch_.release();
    clear_faces();
    release_signs();
    if (listed_tex_)
    {
        gpu::destroy(listed_tex_);
        listed_tex_ = nullptr;
    }
    listed_tex_key_.clear(); // so the held item's picture is made again on the next frame
    if (view_tex_)
    {
        gpu::destroy(view_tex_);
        view_tex_ = nullptr;
        view_tex_w_ = view_tex_h_ = 0;
    }
    if (portal_.tex)
    {
        gpu::destroy(portal_.tex);
        portal_.tex = nullptr;
    }
    portal_ = PortalCache{};
    for (PictureCache& c : picture_)
        if (c.tex)
        {
            gpu::destroy(c.tex);
            c.tex = nullptr;
        }
}

// From the main menu's settings: mouse look, and the graphics options (Geometry Edge Glow and
// the models (Wireframe off) are recorded here for the renderer; both are off by default).
void Hallway::set_controls(int sensitivity_percent, bool invert_y)
{
    look_ = 0.0025f * float(sensitivity_percent) / 100.0f;
    invert_y_ = invert_y;
}

// How big a crate's picture is drawn (the setup menu's MODELS section). Changing it throws
// the cache away, because every picture in it is the wrong size now.
void Hallway::set_face_px(uint32_t px)
{
    const int n = std::clamp(int(std::min<uint32_t>(px, INT32_MAX)), 16, texture_px_);
    if (n == face_px_) return;
    face_px_ = n;
    clear_faces();
}

void Hallway::set_model_cache(int megabytes)
{
    face_budget_mb_ = uint32_t(std::max(megabytes, 8));
    while (faces_.size() > face_capacity())
    {
        auto oldest = faces_.begin();
        for (auto it = faces_.begin(); it != faces_.end(); ++it)
            if (it->second.used < oldest->second.used) oldest = it;
        if (oldest->second.tex) gpu::destroy(oldest->second.tex);
        faces_.erase(oldest);
    }
}

void Hallway::set_graphics(bool edge_glow, bool real_graphics, bool door_portals)
{
    edge_glow_ = edge_glow;
    real_graphics_ = real_graphics;
    door_portals_ = door_portals;
    for (Models& m : models_) m = Models{}; // reloaded on first use (picks up edited files)
}

// True if tile dt away is the start of this line's loop, which the double start flag marks: a
// door there leads to every other line's start too (a door keeps your angle, and 0 is 0 on
// every line), so every line starts together here, wherever the loop comes round.
bool Hallway::all_start(int64_t dt) const
{
    return offset_loop_tile(all_loops_[li_], all_loop_tiles_[li_], dt).is_zero();
}

BigUint Hallway::offset_loop_tile(const LineLoop& loop, const BigUint& loop_tile, int64_t dt)
{
    const BigUint& tiles = loop.tiles();
    if (tiles.bit_length() <= 62)
    {
        auto u64 = [](const BigUint& v) {
            BigUint hi = v;
            hi >>= 32;
            return (uint64_t(hi.low_bits(32)) << 32) | v.low_bits(32);
        };
        const int64_t n = int64_t(u64(tiles));
        const int64_t cur = int64_t(u64(loop_tile));
        return BigUint(uint64_t(((cur + dt % n) % n + n) % n));
    }
    BigUint r = loop_tile;
    if (dt >= 0)
    {
        r += BigUint(uint64_t(dt));
        if (r >= tiles) r -= tiles;
    }
    else
    {
        const BigUint d(0 - uint64_t(dt));
        if (r >= d) r -= d;
        else
        {
            r += tiles;
            r -= d;
        }
    }
    return r;
}

// How many books tile dt holds: all of them, except the last tile of a padded loop.
uint32_t Hallway::books_in_tile(int64_t dt) const
{
    // The binary line's files are in the left wall's slots, which come first.
    const uint32_t most = on_binary() ? uint32_t(sieve::books_per_tile() / 2) : uint32_t(sieve::books_per_tile());
    if (loop_.fills_whole_tiles()) return most;
    BigUint lt = offset_loop_tile(dt);
    lt.add_small(1);
    return std::min(most, lt == loop_.tiles() ? uint32_t(sieve::books_per_tile() - loop_.padding()) : uint32_t(sieve::books_per_tile()));
}

// A file's place on the binary line to its place in the loop and back: with h slots a wall,
// unit u stands in tile u / h, left-wall slot u mod h, so its loop position is
// (u / h) * 2h + u mod h. Both are shifts, since h is a power of two. The identity elsewhere.
BigUint Hallway::loop_pos(const BigUint& unit) const
{
    const size_t h = size_t(std::countr_zero(uint32_t(sieve::books_per_tile() / 2)));
    BigUint tiles = unit;
    tiles >>= h;
    BigUint pos = tiles;
    pos <<= h + 1;
    BigUint below = tiles;
    below <<= h;
    BigUint slot = unit;
    slot -= below;
    pos += slot;
    return pos;
}

BigUint Hallway::unit_of_pos(const BigUint& pos) const
{
    const size_t h = size_t(std::countr_zero(uint32_t(sieve::books_per_tile() / 2)));
    BigUint tiles = pos;
    tiles >>= h + 1;
    BigUint at = tiles;
    at <<= h + 1;
    BigUint slot = pos;
    slot -= at;
    BigUint unit = tiles;
    unit <<= h;
    unit += slot;
    return unit;
}

// What a file's first bytes say it is: file-kinds-v1 (sieve/filekind.hpp), which the binary
// line's filters read too, so the label and the filters always agree.
std::string Hallway::file_type(const std::vector<uint8_t>& h, uint64_t size) { return sieve::file_kind(h, size); }

Space::Digits Hallway::title_for_name(const std::string& name) const
{
    const TitledSpace& ts = *titled_[kBinaryLine];
    if (!ts.title_space() || !unit_line(LineKind::Text).alphabet) return ts.blank_title();
    const Space& t = *ts.title_space();
    const CanonResult c = canonicalise_text(name, *unit_line(LineKind::Text).alphabet, t.unit_length(), unit_line(LineKind::Text).canon);
    return c.units.empty() ? ts.blank_title() : t.digits_of(c.units[0]);
}

const std::string& Hallway::hex_of(const Book& b)
{
    if (!b.is_file) return b.hex;
    // A survivor's compact address and a file's place on the line are both kept, for the last
    // file asked: the item page asks every frame, and either is as long as the file.
    const bool survivor = b.survivor && binary_sieve_;
    if (!(memo_hex_ok_ && memo_index_ == b.index && memo_hex_survivor_ == survivor))
    {
        if (!(memo_index_ == b.index)) memo_file_ok_ = false;
        memo_index_ = b.index;
        memo_hex_survivor_ = survivor;
        sieve::cli::timings::Scope timed("hallway.file.hex");
        memo_hex_ = survivor ? binary_sieve_->hex_of(b.index) : titled_[kBinaryLine]->hex_of(b.index);
        memo_hex_ok_ = true;
    }
    return memo_hex_;
}

const BinarySpace::Bytes& Hallway::file_of(const Book& b)
{
    static const BinarySpace::Bytes kNone;
    if (!b.is_file) return kNone;
    // By its place on binary-v1 itself, which neither the ordering nor the filters change.
    // (Read in place when the item keeps it: it is as large as the file, and this runs every frame.)
    BigUint found;
    if (!b.content) found = titled_[kBinaryLine]->parts_at(b.index, mode_).content;
    const BigUint& content = b.content ? *b.content : found;
    if (!(memo_file_ok_ && memo_content_ == content))
    {
        memo_content_ = content;
        {
            sieve::cli::timings::Scope timed("hallway.file.bytes");
            memo_file_ = binary_space_->bytes_at(content, AddressMode::Positional);
        }
        sieve::cli::timings::Scope timed("hallway.file.vault");
        memo_withheld_ = cli::vault::withheld_bytes(memo_file_);
        memo_file_ok_ = true;
    }
    return memo_file_;
}

bool Hallway::file_withheld(const Book& b)
{
    if (!b.is_file) return false;
    if (b.file_vault < 0 && b.room_slot >= 0)
    {
        std::lock_guard<std::mutex> lock(vault_mx_);
        if (vault_done_gen_ == room_gen_)
            if (const auto it = vault_done_.find(uint32_t(b.room_slot)); it != vault_done_.end()) b.file_vault = it->second;
    }
    if (b.file_vault < 0)
    {
        file_of(b);
        b.file_vault = memo_withheld_ ? 1 : 0;
    }
    return b.file_vault == 1;
}

std::string Hallway::short_hex_of(const Book& b)
{
    if (!b.is_file || (b.survivor && binary_sieve_)) return short_address(hex_of(b));
    if (memo_hex_ok_ && memo_index_ == b.index && !memo_hex_survivor_) return short_address(memo_hex_);
    // The same text short_address(hex_of(b)) gives: the number zero-padded to the line's width,
    // its first and last twelve digits, and the width, from a shift and the low limb alone.
    const size_t width = titled_[kBinaryLine]->hex_width();
    if (width <= 28) return short_address(hex_of(b));
    BigUint top = b.index;
    top >>= 4 * (width - 12);
    BigUint low = b.index;
    BigUint high = b.index;
    high >>= 48;
    high <<= 48;
    low -= high;
    return top.to_hex(12) + "..." + low.to_hex(12) + " (" + std::to_string(width) + " digits)";
}

void Hallway::stop_vault_ahead()
{
    vault_want_gen_ = ~uint64_t(0) - 1; // no room: the worker stops at its next file
    if (vault_thread_.joinable()) vault_thread_.join();
}

void Hallway::vault_ahead()
{
    // Worth it only where a file's bytes take noticeable time: a binary line of long files.
    if (!on_binary() || binary_space_->max_bytes() < large_file_bytes() || vault_started_gen_ == room_gen_) return;
    // Once your room's files are all on the shelf (book() has been asked for each).
    const uint32_t half = uint32_t(sieve::books_per_tile() / 2);
    std::vector<std::pair<uint32_t, BigUint>> todo;
    for (uint32_t slot = 0; slot < half; ++slot)
    {
        const auto it = cache_.find(int64_t(slot));
        if (it == cache_.end()) return; // not built yet: try again next frame
        const Book& b = it->second;
        if (b.is_file && b.content && b.file_vault < 0) todo.emplace_back(slot, *b.content);
    }
    vault_started_gen_ = room_gen_;
    if (vault_thread_.joinable())
    {
        vault_want_gen_ = ~uint64_t(0) - 1;
        vault_thread_.join();
    }
    {
        std::lock_guard<std::mutex> lock(vault_mx_);
        vault_done_.clear();
        vault_done_gen_ = room_gen_;
    }
    const uint64_t gen = room_gen_;
    vault_want_gen_ = gen;
    // Nearest the middle of the wall first, where you are most likely to look.
    std::sort(todo.begin(), todo.end(), [&](const auto& a, const auto& c) {
        auto dist = [&](uint32_t s) { return std::abs(int(s % 16) - 8); };
        return dist(a.first) < dist(c.first);
    });
    vault_thread_ = std::thread([this, gen, todo = std::move(todo)] {
        for (const auto& [slot, place] : todo)
        {
            if (vault_want_gen_ != gen) return; // the room is gone
            const BinarySpace::Bytes f = BinarySpace::file_at_place(place);
            const int8_t verdict = cli::vault::withheld_bytes(f) ? 1 : 0;
            std::lock_guard<std::mutex> lock(vault_mx_);
            if (vault_done_gen_ == gen) vault_done_[slot] = verdict;
        }
    });
}

// The vault: a model's .obj, a melody's MIDI file, a file's bytes (file_withheld), every picture
// drawn by PDQ (an image, each frame of a video, every cover), and text as a file written out
// (vault_decode.hpp): a title, a book's each page, and its pages read as one, since a file too long
// for a page runs on over the next. Never by what the text says (docs/VAULT.md). Failed closed,
// everything is withheld.
Hallway::VaultCheck Hallway::vault_check(const Book& b) const
{
    VaultCheck c;
    if (b.empty) return c;
    c.line = &line();
    if (b.ai) return c; // a model's weights are numbers, not a picture or a text: nothing to judge (what it says is made, not shelved)
    c.covers = &unit_line(LineKind::Image).image;
    if (b.parts) c.parts = *b.parts;
    c.cover = b.cover;
    if (!b.parts && !b.title.empty()) c.title = title_text(b);
    if (b.model && model_space_) c.obj = model_space_->to_obj(*b.model);
    else if (b.world && world_space_) c.obj = world_space_->to_obj(*b.world); // a world as its .obj, as a model is
    c.model = (b.model && model_space_) || (b.world && world_space_);
    c.file = b.is_file; // worked out with its bytes: file_withheld
    if (!c.parts && !c.model && !c.file) c.unit = b.unit;
    return c;
}

bool Hallway::VaultCheck::pictures() const
{
    if (!line) return false;
    if (parts || !cover.empty()) return true;
    return !unit.empty() && (line->kind == LineKind::Image || line->kind == LineKind::Video);
}

bool Hallway::VaultCheck::verdict() const
{
    if (!line) return false; // an empty slot
    // A cover (a book's, or an audio or video unit's on a titled line) is a picture of its own.
    if (parts && cli::picture_withheld(*covers, parts->cover)) return true;
    if (!cover.empty() && cli::picture_withheld(*covers, cover)) return true;
    if (!title.empty() && cli::vault::withheld_written(title)) return true;
    if (parts)
    {
        const Line& l = *line;
        if (cli::vault::withheld_written(utf8_encode(l.space.text_of(parts->title)))) return true;
        std::string all;
        for (const auto& page : parts->pages)
        {
            if (cli::unit_withheld(l, page)) return true;
            std::string t = utf8_encode(l.space.text_of(page));
            while (!t.empty() && t.back() == ' ') t.pop_back();
            all += t + "\n";
        }
        return parts->pages.size() > 1 && cli::vault::withheld_written(all);
    }
    if (model) return cli::vault::withheld_bytes(std::vector<uint8_t>(obj.begin(), obj.end()));
    if (file) return false;
    return !unit.empty() && cli::unit_withheld(*line, unit);
}

void Hallway::vault_queue(int64_t key, VaultCheck check)
{
    {
        std::lock_guard<std::mutex> lock(vault_pic_mx_);
        vault_pic_jobs_.push_back({key, room_gen_, std::move(check)});
    }
    vault_pic_gen_ = room_gen_;
    if (vault_pic_threads_.empty())
    {
        const unsigned n = std::max(2u, std::thread::hardware_concurrency()) - 1; // (0 when it cannot tell)
        for (unsigned i = 0; i < n; ++i)
            vault_pic_threads_.emplace_back([this] {
                for (;;)
                {
                    VaultJob job;
                    {
                        std::unique_lock<std::mutex> lock(vault_pic_mx_);
                        vault_pic_cv_.wait(lock, [this] { return vault_pic_stop_ || !vault_pic_jobs_.empty(); });
                        if (vault_pic_stop_) return;
                        job = std::move(vault_pic_jobs_.front());
                        vault_pic_jobs_.pop_front();
                        if (job.gen != vault_pic_gen_) continue; // a room since left: its items are gone
                        ++vault_pic_running_;
                    }
                    bool verdict = true; // failed closed, as everywhere in the vault
                    try
                    {
                        verdict = job.check.verdict();
                    }
                    catch (const std::exception&)
                    {
                    }
                    std::lock_guard<std::mutex> lock(vault_pic_mx_);
                    vault_pic_done_.emplace_back(job.key, job.gen, verdict);
                    --vault_pic_running_;
                }
            });
    }
    vault_pic_cv_.notify_one();
}

void Hallway::vault_collect()
{
    vault_pic_gen_ = room_gen_;
    std::vector<std::tuple<int64_t, uint64_t, bool>> done;
    {
        std::lock_guard<std::mutex> lock(vault_pic_mx_);
        if (vault_pic_done_.empty()) return;
        done.swap(vault_pic_done_);
    }
    for (const auto& [key, gen, verdict] : done)
    {
        if (gen != room_gen_) continue;
        const auto it = cache_.find(key);
        if (it == cache_.end() || !it->second.vault_pending) continue; // (decided on the spot already)
        it->second.withheld = verdict;
        it->second.vault_pending = false;
    }
}

void Hallway::settle_vault()
{
    for (;;)
    {
        {
            std::lock_guard<std::mutex> lock(vault_pic_mx_);
            const bool idle = vault_pic_running_ == 0 && std::none_of(vault_pic_jobs_.begin(), vault_pic_jobs_.end(),
                                                                      [this](const VaultJob& j) { return j.gen == room_gen_; });
            if (idle) break;
        }
        SDL_Delay(1);
    }
    vault_collect();
}

void Hallway::stop_vault_pictures()
{
    {
        std::lock_guard<std::mutex> lock(vault_pic_mx_);
        vault_pic_stop_ = true;
        vault_pic_jobs_.clear();
    }
    vault_pic_cv_.notify_all();
    for (auto& t : vault_pic_threads_)
        if (t.joinable()) t.join();
    vault_pic_threads_.clear();
}

// Puts down what is in hand if the vault withholds it; true if it did.
bool Hallway::refuse_if_withheld()
{
    if (!in_hand_ || !withheld(*in_hand_)) return false;
    in_hand_.reset();
    message(tr("vault.withheld"));
    refused_ = true;
    return true;
}

void Hallway::set_thin(bool on, int line)
{
    if (on && thin_ && thin_line_ < 0) return; // already thin everywhere
    if (thin_ == on && (!on || thin_line_ == line)) return;
    thin_ = on;
    thin_line_ = on ? line : -1;
    cache_.clear();
    ++room_gen_;
    clear_faces();
}

void Hallway::busy(const std::string& word, const std::function<void()>& job)
{
    // Off the main thread (a hallway built with scripted keys runs them while it is built) there
    // is no window to keep answering: the job simply runs.
    if (!SDL_IsMainThread())
    {
        job();
        return;
    }
    auto work = std::async(std::launch::async, job);
    const Uint64 since = SDL_GetTicks();
    bool quit = false;
    while (work.wait_for(std::chrono::milliseconds(16)) != std::future_status::ready)
    {
        SDL_Event e;
        while (SDL_PollEvent(&e))
            if (e.type == SDL_EVENT_QUIT) quit = true;
        const Uint64 waited = SDL_GetTicks() - since;
        if (waited < 200) continue;
        int ww = 0, wh = 0;
        SDL_GetCurrentRenderOutputSize(r_, &ww, &wh);
        SDL_SetRenderDrawColor(r_, 0, 0, 0, 255);
        SDL_RenderClear(r_);
        const float scale = 4.0f;
        // Centred on the word alone, so the dots grow to the right and it does not jump.
        const float x = (float(ww) - text_width(word, scale)) * 0.5f, y = (float(wh) - 8.0f * scale) * 0.5f;
        text(x, y, word + std::string(size_t((waited / 400) % 4), '.'), scale, SDL_Color{255, 60, 60, 255});
        present(r_);
    }
    if (quit)
    {
        SDL_Event q{};
        q.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&q);
    }
    work.get(); // rethrows here anything the job threw
}

std::optional<BigUint> Hallway::room_unit(uint32_t slot)
{
    if (room_first_gen_ != room_gen_)
    {
        room_first_ = loop_.unit_index(offset_loop_tile(0), 0);
        room_first_file_.reset();
        if (room_first_ && on_binary()) room_first_file_ = unit_of_pos(*room_first_);
        room_first_gen_ = room_gen_;
    }
    if (!room_first_) return std::nullopt;
    BigUint i = *room_first_;
    i.add_small(slot);
    if (!(i < loop_.units())) return std::nullopt;
    return i;
}

BigUint Hallway::file_place(int64_t dt, uint32_t slot, const BigUint& pos)
{
    const uint32_t half = uint32_t(sieve::books_per_tile() / 2);
    if (dt != 0 || slot >= half || room_first_gen_ != room_gen_ || !room_first_file_) return unit_of_pos(pos);
    BigUint f = *room_first_file_;
    f.add_small(slot);
    return f;
}

void Hallway::find_room_files()
{
    sieve::cli::timings::Scope timed("hallway.walk.find"); // the room's files, side by side
    found_.clear();
    found_gen_ = room_gen_;
    if (!on_binary()) return;
    const bool compact = effective_mode() == FilterMode::Compact;
    if (compact && (!binary_sieve_ || !binary_sieve_->can_rank())) return;
    const bool judge = !compact && binary_sieve_ && !binary_sieve_->empty() && binary_sieve_->needs_file();
    // The slots of your room that hold files (the left wall), each to its survivor number.
    std::vector<std::pair<uint32_t, BigUint>> todo;
    const uint32_t half = uint32_t(sieve::books_per_tile() / 2);
    for (uint32_t slot = 0; slot < half; ++slot)
    {
        if (cache_.count(int64_t(slot))) continue;
        if (const auto idx = room_unit(slot)) todo.emplace_back(slot, file_place(0, slot, *idx));
    }
    if (todo.size() < 2) return;
    std::vector<FoundFile> out(todo.size());
    std::vector<char> ok(todo.size(), 0);
    std::atomic<size_t> next{0};
    auto work = [&] {
        for (size_t i; (i = next++) < todo.size();)
            try
            {
                if (compact)
                {
                    const BinarySpace::Bytes f = binary_sieve_->file_at(todo[i].second, mode_);
                    out[i].size = f.size();
                    out[i].head.assign(f.begin(), f.begin() + std::ptrdiff_t(std::min<size_t>(16, f.size())));
                    out[i].content = binary_space_->index_of(f, AddressMode::Positional);
                }
                else
                {
                    TitledSpace::Parts tp = titled_[kBinaryLine]->parts_at(todo[i].second, mode_);
                    out[i].title = std::move(tp.title);
                    out[i].head = file_head(tp.content, 16, out[i].size);
                    if (judge)
                    {
                        out[i].failed_by = binary_sieve_->first_failure_of(BinarySpace::file_at_place(tp.content));
                        out[i].judged = true;
                    }
                    out[i].content = std::move(tp.content);
                }
                ok[i] = 1;
            }
            catch (...) {} // left to book(), which says why
    };
    work_on_threads(std::max(1u, std::min<unsigned>(std::thread::hardware_concurrency(), unsigned(todo.size()))), work);
    for (size_t i = 0; i < todo.size(); ++i)
        if (ok[i]) found_.emplace(todo[i].first, std::move(out[i]));
}

void Hallway::judge_listed_ahead()
{
    if (listed_ahead_gen_ != room_gen_) listed_ahead_.clear();
    listed_ahead_gen_ = room_gen_;
    if (!on_listed() || stack().empty()) return;
    // Only where a frame asks each item in view whether it passes (render's edge and model loops).
    const FilterMode fm = effective_mode();
    if (fm != FilterMode::Mark && fm != FilterMode::Hide && fm != FilterMode::Excluded) return;
    sieve::cli::timings::Scope timed("hallway.walk.judge"); // the items in view, side by side
    // The items in view that book() has not worked out yet, each with its place on the line: no
    // more than the cache has room for (with those already judged and waiting), since book() clears
    // a cache that overflows and the verdicts with it. Your own room first, then outwards.
    const size_t kept = cache_.size() + listed_ahead_.size(), room = kept < cached_units() ? cached_units() - kept : 0;
    std::vector<std::pair<int64_t, BigUint>> todo;
    const int back = view_rooms();
    for (int d = 0; d <= back && todo.size() < room; ++d)
        for (int side = 0; side < (d == 0 ? 1 : 2); ++side) // (the room you stand in once, the others either side)
        {
            const int t = side == 0 ? d : -d;
            if (thin() && t != 0) continue; // (book() leaves them bare)
            const Vec3 shift{0, 0, t * kTile};
            if (!cam_.box_visible(tile_lo_ + shift, tile_hi_ + shift)) continue;
            const uint32_t books = books_in_tile(t);
            for (uint32_t slot = 0; slot < books && todo.size() < room; ++slot)
            {
                const int64_t key = int64_t(t) * int64_t(sieve::books_per_tile()) + slot;
                if (cache_.count(key) || listed_ahead_.count(key)) continue;
                if (const auto idx = t == 0 ? room_unit(slot) : loop_.unit_index(offset_loop_tile(t), slot)) todo.emplace_back(key, *idx);
            }
        }
    if (todo.size() < 2) return; // (one is judged as quickly by book())
    const ListedShelf& sh = listed_shelf();
    const FilterStack& st = stack();
    const BigUint places = sh.size();
    std::vector<int> fail(todo.size(), 0);
    std::vector<char> ok(todo.size(), 0);
    std::atomic<size_t> next{0};
    auto work = [&] {
        for (size_t i; (i = next++) < todo.size();)
            try
            {
                // (an item its filters never judge, the index or a known fractal, is left to book())
                if (const auto u = sh.unit(todo[i].second))
                {
                    fail[i] = st.first_failure_at(*u, todo[i].second, places);
                    ok[i] = 1;
                }
            }
            catch (...) {} // left to book(), which says why
    };
    work_on_threads(std::max(1u, std::min<unsigned>(std::thread::hardware_concurrency(), unsigned(todo.size()))), work);
    for (size_t i = 0; i < todo.size(); ++i)
        if (ok[i]) listed_ahead_.emplace(todo[i].first, std::make_pair(std::move(todo[i].second), fail[i]));
}

void Hallway::warm_room()
{
    find_room_files();
    for (uint32_t slot = 0; slot < sieve::books_per_tile(); ++slot) (void)book(0, slot);
    found_.clear();
    if (in_hand_ && in_hand_->is_file)
    {
        (void)file_of(*in_hand_);
        (void)hex_of(*in_hand_);
    }
}

void Hallway::set_binary_length(uint64_t bytes)
{
    if (bytes == binary_space_->max_bytes()) return;
    const std::string key = unit_line(LineKind::Text).space.key();
    const TitledSpace& old = *titled_[kBinaryLine];
    binary_space_ = std::make_unique<BinarySpace>(std::max<uint64_t>(1, bytes), key);
    titled_[kBinaryLine] = std::make_unique<TitledSpace>(old.title_space(), std::nullopt, binary_space_->size(), binary_space_->shape(), key);
    memo_hex_ok_ = memo_file_ok_ = false;
    rebuild_binary_sieve();
    rebase();
}

void Hallway::rebuild_ai_sieve()
{
    ai_compact_.reset();
    ai_stack_.reset();
    try
    {
        ai_stack_ = std::make_unique<FilterStack>(sieve::cli::build_stack(sieve::cli::ai_filter_line(*ai_space_), ai_filters_));
        if (!ai_stack_->empty() && ai_stack_->ranker())
            ai_compact_ = std::make_unique<CompactLine>(*ai_stack_->ranker(), unit_line(LineKind::Text).space.key(), ai_stack_->id());
    }
    catch (const std::exception& e)
    {
        std::cerr << "filters for the AI line: " << e.what() << "\n";
        ai_stack_.reset();
        modes_[kAiLine] = FilterMode::Off;
    }
}

void Hallway::rebuild_model_sieve()
{
    try
    {
        model_sieve_ = std::make_unique<ModelSieve>(build_model_sieve(*model_space_, model_filters_));
    }
    catch (const std::exception& e)
    {
        std::cerr << "filters for the models line: " << e.what() << "\n";
        model_sieve_.reset();
    }
}

void Hallway::rebuild_binary_sieve()
{
    if (memo_hex_survivor_) memo_hex_ok_ = false; // a survivor's compact address changes with the filters
    try
    {
        // The other lines as not-an-item-v1 recognises their items (text, image, audio, video, models).
        const BinaryItems items = binary_items(&unit_line(LineKind::Text), &unit_line(LineKind::Image), &unit_line(LineKind::Video), &unit_line(LineKind::Audio), model_space_.get());
        binary_sieve_ = std::make_unique<BinarySieve>(build_binary_sieve(*binary_space_, binary_filters_, &items));
    }
    catch (const std::exception& e)
    {
        std::cerr << "filters for the binary line: " << e.what() << "\n";
        binary_sieve_.reset();
    }
}

const BigUint& Hallway::line_units() const
{
    if (!on_binary()) return loop_.units();
    return effective_mode() == FilterMode::Compact ? binary_sieve_->count() : titled_[kBinaryLine]->size();
}

// The books of one tile, slot by slot (4 edges each), drawn separately so padding can be bare.
// `varied`: heights vary from slot to slot; else every book is the same size (audio, video).
std::vector<std::array<Segment, 4>> Hallway::build_books(bool varied)
{
    std::vector<std::array<Segment, 4>> out(sieve::books_per_tile());
    for (uint32_t k = 0; k < uint32_t(sieve::books_per_tile()); ++k)
    {
        const BookSlot b = BookSlot::of(0, k);
        Vec3 f[4];
        book_face(0, b.side, b.row, b.col, f, varied);
        out[k] = {Segment{f[0], f[1]}, Segment{f[1], f[2]}, Segment{f[2], f[3]}, Segment{f[3], f[0]}};
    }
    return out;
}

// The File Locator in the world: weighed under this hallway's lines and filters (the pages, image,
// audio and video lines' units, and the binary line's filters and length), and Go to it walks to
// the file. A file longer than the BINARY length is still reached, after a second press: the line
// is made exactly long enough for it, the hallway goes thin (only your room kept), and the ordering
// positional, the one in which the address is the file's own hex dump plus 0101...01 and costs no
// shuffle to find.
FileLocator::Host Hallway::locator_host()
{
    FileLocator::Host h;
    h.lines = [this] {
        cli::WeighLines wl;
        wl.pages = &unit_line(LineKind::Text);
        wl.image = &unit_line(LineKind::Image);
        wl.audio = &unit_line(LineKind::Audio);
        wl.video = &unit_line(LineKind::Video);
        wl.filters = filters_;
        wl.binary_bytes = binary_space_->max_bytes();
        return wl;
    };
    h.ink = [this] { return theme().edge; };
    h.binary_bytes = [this] { return binary_space_->max_bytes(); };
    // An installer's items, on the lines of this hallway's shapes: its pages and its AI line.
    h.item_args = [this] {
        cli::Args a;
        const Line& pages = unit_line(LineKind::Text);
        a.opts["alphabet"] = pages.alphabet ? pages.alphabet->id() : std::string("lower27");
        a.opts["page-length"] = std::to_string(pages.space.unit_length());
        if (ai_space_)
        {
            a.opts["ai-layers"] = std::to_string(ai_space_->shape().layers);
            a.opts["ai-width"] = std::to_string(ai_space_->shape().width);
            a.opts["ai-heads"] = std::to_string(ai_space_->shape().heads);
            a.opts["ai-bits"] = std::to_string(ai_space_->shape().bits);
        }
        return a;
    };
    h.go = [this](const std::vector<uint8_t>& bytes, const std::string& name, bool past) {
        if (pause_open_) close_pause();
        walk_to_file(bytes, name, past);
    };
    h.use_filters = [this](const FilterConfig& f) {
        // As Return on COST does: the settings saved, and a hallway built with them (app_main).
        tailored_ = f;
        tailored_unit_.reset();
        locator_.close();
        request_ = Request::Tailored;
    };
    h.closed = [this] {
        if (!pause_open_) SDL_SetWindowRelativeMouseMode(window_, true);
    };
    return h;
}


void Hallway::walk_to_file(const std::vector<uint8_t>& bytes, const std::string& name, bool past)
{
    sieve::cli::timings::Scope timed("hallway.walk"); // to a file: the line made long enough, and the place
    if (cli::vault::withheld_bytes(bytes)) // the vault: nowhere to walk to
    {
        message(tr("vault.withheld"));
        return;
    }
    // What touches the renderer (the pictures let go, the line's colours), here; then the rest,
    // which for a file of megabytes takes seconds, on a worker while the window says LOCATING.
    if (past)
    {
        set_thin(true, kBinaryLine);
        mode_ = AddressMode::Positional;
    }
    clear_faces();
    if (!on_binary())
    {
        binary_from_ = 0; // its door leads to pages, as when you start on binary
        drop_in_hand();
        set_line(kBinaryLine);
    }
    busy(tr("locating"), [&] {
        if (past)
        {
            sieve::cli::timings::Scope t1("hallway.walk.length"); // the line made long enough
            set_binary_length(bytes.size());
        }
        const Space::Digits title = title_for_name(name); // its name is its title
        walked_names_[cli::sha256_hex(bytes)] = name;
        {
            sieve::cli::timings::Scope t2("hallway.walk.place"); // the file's place, and you there
            go_to_file(bytes, true, &title);
        }
        sieve::cli::timings::Scope t3("hallway.walk.room"); // the room's items, ahead of drawing them
        warm_room();
    });
    message(trf(past ? "loc.went_past" : "msg.warped.file", {std::to_string(bytes.size())}));
}

} // namespace hallway::hall
