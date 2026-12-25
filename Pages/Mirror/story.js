// The story: books, chapters, and the shelf that remembers them. A chapter with stops can be played, and so can
// one with a tale, which branches (tale.js, tales.js). One with neither is planned. On the map a stop is a map's number, how long to stay, and the words. In the tunnel (page "walk") it is a
// place to stand ("at", "look", "up"), and what to do there: roll the mirrors ("pull"), open the "door", splice the
// loops ("joined"), "wave", how many "laps" the light goes, and how long "ago" the goggles show.
// The map, the tunnel, Sieve or a printed book can all use the same list. Never reuse an id: readers' places hang on it.
(function (root) {
  "use strict";
  const STORY = { format: "mirror-story-v1", space: "mirror-map-v2", title: "The Mirror", books: [
    {"id":"across","title":"Across all three","years":"2026 to the end","about":"Chapters that run through the whole story.","chapters":[
      {"id":"the-long-building","title":"The long building","who":"The Earth","year":2026,"map":"0","about":"The whole plan, from one tunnel to a planet that is all eye. Ten stops.","stops":[
        {"map":"0","stay":7,"say":"This is the Earth, now. One day it could be a mirror."},
        {"map":"883","stay":9,"say":"It starts in one place: old, quiet rock in the middle of Canada. One loop of light, underground. Look into it, and you see your own back."},
        {"map":"2354","stay":9,"say":"The loop is opened, led round the next piece of ground, and closed again. It is always one loop, and it never goes dark."},
        {"map":"2989","stay":10,"say":"It covers the Earth. But it must not shut itself in, so some of the ground is left open. Those are its eyes. They look out, in, and at each other."},
        {"map":"3454","stay":10,"say":"There is no ground left to live on. Elevators go up, and most of the people go with them."},
        {"map":"4685","stay":10,"say":"The Mirror builds upwards, on top of itself. This is the year it reaches space."},
        {"map":"5266","stay":11,"say":"It now grows by more than a light-second every second. From here on it forgets nothing. Everything is recorded, but the oldest light still going round is from 2572, and it will be for good."},
        {"map":"6629","stay":10,"say":"It has grown past the tops of its own elevators."},
        {"map":"7496","stay":11,"say":"There is no Earth left to build with. The Mirror is twenty-four times as wide as the world it was made from, and lighter than air."},
        {"map":"91013212","stay":11,"say":"It could go another way. Give OLAP a tenth of the digging, and there is room below for everyone. Nobody has to leave."}
      ]},
      {"id":"the-one-who-stayed","title":"The one who stayed","who":"A child, then an eye-minder, then part of the Mirror","year":2440,"map":"3206","about":"A draft by Claude, to try the idea: one life, told from inside. Eight stops.","stops":[
        {"map":"2935","stay":10,"say":"I was seven when the loop came past our house. They let me look in. A girl stood a long way off with her back to me, and when I waved, she waved, seven hours later."},
        {"map":"2989","stay":10,"say":"The day they closed the last gap, everybody cheered. Then everybody looked round for somewhere to stand."},
        {"map":"3206","stay":10,"say":"I got a job at an eye. You keep the glass clean, you write down what it sees. My mother said it was a job for a machine. She was right, but not yet."},
        {"map":"3454","stay":11,"say":"Our street's lift left on a Tuesday. There was a seat with my name on it. I told them somebody should stay and mind the eye."},
        {"map":"3671","stay":11,"say":"I got old. The Mirror asked if I would like to carry on. It had been building itself for years by then, and it said building me would be no trouble."},
        {"map":"4685","stay":10,"say":"The sky went black at noon this year. We are so high now that there is no air over my eye. I don't miss breathing. I do miss wind."},
        {"map":"5266","stay":11,"say":"Nothing falls off the end any more. I asked for the oldest light it had. It was me, a hundred and thirty-four years ago, cleaning the glass."},
        {"map":"7496","stay":12,"say":"The Earth is all used up, and I am still at my eye. Tonight there is a light out there that is not a star. It is signalling. I think they want to see their own backs."}
      ]},
      {"id":"the-first-tour","title":"The first tour","who":"The Earth","year":2026,"map":"0","about":"The first version of the design, kept: loops everywhere, spliced two by two until there is one. Eight stops.","space":"mirror-map-v1","stops":root.TOUR?.stops}
    ]},
    {"id":"one","title":"Book one: The First Second","years":"2026 to 2330","about":"One ridiculous plan, and the people who say yes to it. It ends when the loop is too big to be anybody's.","chapters":[
      {"id":"the-easiest-ground","title":"The easiest ground","who":"A geologist, two hundred people, and whoever comes after","year":2026,"map":"0","about":"A draft by Claude, told on the map. Somebody has to choose where it starts. It's the quietest rock on Earth, and nothing ever happens there, except on Fridays, at eight o'clock. And the people who live on it will have to say yes. It branches, and it can always go on.","tale":(root.TALES || []).find(t => t.id === "the-easiest-ground")},
      {"id":"behind-you","title":"Behind you","who":"A new worker below","year":2062,"map":"279","about":"A draft by Claude: a first day at work, told while you walk through the tunnel. Nine stops.","page":"walk","stops":[
        {"at":[2.2,-7],"look":0,"stay":4,"say":"My first day below. They gave me a lamp, a pair of goggles, and a pipe to follow. Walk towards the light, they said. It isn't as grand as it sounds."},
        {"at":[8.6,5.6],"look":-1.6,"up":0.12,"stay":8,"say":"The light comes out of one pipe here, turns the corner on two mirrors, and goes into the next. There are two thousand rooms like this one."},
        {"at":[8.8,4.4],"look":-1.6,"up":0.1,"pull":1,"stay":13,"say":"Mirrors get tired. So we roll in fresh ones, very slowly, and the whole skill of the job is that the light must never notice."},
        {"at":[12.3,6.3],"look":0,"laps":1,"stay":9,"say":"This is the Box. That is my back. The light left it a seventh of a second ago, and has been forty thousand kilometres since. That's once round the world, folded up under one small piece of Canada."},
        {"at":[12.3,6.3],"look":0,"laps":110,"stay":10,"say":"Send it round a hundred and ten times, and this is me fifteen seconds ago. There isn't much light left. I look as if I know what I'm doing."},
        {"at":[8,10.5],"look":2.6,"ago":4.5,"stay":7,"say":"The goggles are a different trick. Those are only cameras. But there I go, a few seconds ago, walking towards the place where I'm standing."},
        {"at":[7.2,17],"look":1.9,"door":1,"joined":1,"stay":8,"say":"Blueton had a loop of its own, and Blueton was proud of it. Today we joined theirs to ours. Two pipes out, two pipes in. It took a minute."},
        {"at":[12.3,6.3],"look":0,"laps":8,"joined":1,"stay":9,"say":"So I went back to look at my back. And it isn't mine."},
        {"at":[12.3,6.3],"look":0,"laps":8,"joined":1,"wave":1,"stay":9,"say":"I waved. It seemed rude not to. Somewhere a long way off, somebody in Blueton is looking at me from behind, and wondering who I am."}
      ]},
      {"id":"the-second-they-kept","title":"The second they kept","who":"The keeper of a very small loop, and every keeper after","year":2075,"map":"379","about":"A draft by Claude, told on the map. The first second ever caught has a loop of its own, so that it can't get lost. It's somebody's back, and one hand is on its way up. Nobody knows where the hand was going. Then somebody comes in with a stick, and sits down. It branches, and it can always go on.","tale":(root.TALES || []).find(t => t.id === "the-second-they-kept")},
      {"id":"who-may-look","title":"Who may look","who":"Two sisters, and everyone who asks after them","year":2140,"map":"883","about":"A draft by Claude, told in the tunnel. The cameras are opened to everyone. One sister wants to see their mother again, at work, on an ordinary morning. The other wants them switched off tonight. It branches, and it can always go on.","page":"walk","tale":(root.TALES || []).find(t => t.id === "who-may-look")},
      {"id":"the-deep-end","title":"The deep end","who":"A fishing crew, and whoever comes after","year":2320,"map":"2277","about":"A draft by Claude, told on the map. The loop goes into the sea, and lies down on top of the best fishing there is. The crew are given a job, and a hat each, and paid to sit there and see that nobody fishes. Nothing happens for fifteen years. Then the fish come back. It branches, and it can always go on.","tale":(root.TALES || []).find(t => t.id === "the-deep-end")}
    ]},
    {"id":"two","title":"Book two: No Ground Left","years":"2330 to 2502","about":"The loop comes past everybody's house. It ends as people leave, and the Earth sends out a signal.","chapters":[
      {"id":"everyones-loop","title":"Everyone's loop","who":"The mayor of a small town, and whoever comes after","year":2350,"map":"2509","about":"A draft by Claude, told on the map. Every town with a loop of its own is asked to join it to the big one. You'd see an hour, instead of a second. But when two loops join, the light swaps over, and you get the town next door. It branches, and it can always go on.","tale":(root.TALES || []).find(t => t.id === "everyones-loop")},
      {"id":"room-below","title":"Room below","who":"A family who can't agree, and everyone who comes after them","year":2400,"map":"12744722","about":"A draft by Claude, and the first story that branches. One vote each, and you cast the last one: how much of the digging goes to the Mirror, and how much to room for people. Then somebody has to live in it. It has 51 endings, and none of them is the end.","tale":(root.TALES || []).find(t => t.id === "room-below")},
      {"id":"the-last-gap","title":"The last gap","who":"The crew that closes it, and whoever comes after","year":2412,"map":"2989","about":"A draft by Claude, told on the map. The last piece of open ground on the Earth is at the bottom of the sea, and it's exactly the size of a football pitch. Two crews have until Friday to close it. They play one match first. It branches, and it can always go on.","tale":(root.TALES || []).find(t => t.id === "the-last-gap")},
      {"id":"the-last-lift","title":"The last lift","who":"A lift operator, and whoever comes after","year":2501,"map":"3678","about":"A draft by Claude, told on the map. Up and down for twenty-nine years, taking people away. On the last trip there are eleven empty seats, and a list of the people who said they would come. It branches, and it can always go on.","tale":(root.TALES || []).find(t => t.id === "the-last-lift")},
      {"id":"the-signal","title":"The signal","who":"Everyone who left, in front of one wall","year":2502,"map":"3686","about":"A draft by Claude, told on the map. The loop opens, and the last nine days of the Earth play out into space. A long way off, a town gets its chairs out and looks for people it knows. Then somebody asks who else is watching. It branches, and it can always go on.","tale":(root.TALES || []).find(t => t.id === "the-signal")}
    ]},
    {"id":"three","title":"Book three: The Long Loop","years":"2502 to 2994, and after","about":"Nobody is in charge of it now. It builds out into space, and it keeps its eyes open.","chapters":[
      {"id":"standing-up","title":"Standing up","who":"The Mirror, learning, and whoever comes by","year":2552,"map":"4073","about":"A draft by Claude, told on the map by the Mirror itself. It's as tall as steel can be piled. To go any higher it has to learn to stand, and there's hardly anybody left to ask. So it asks the one who stayed. It branches, and it can always go on.","tale":(root.TALES || []).find(t => t.id === "standing-up")},
      {"id":"around-the-sun","title":"Around the Sun","who":"The builders who went ahead, and whoever comes after","year":2572,"map":"4228","about":"A draft by Claude, told on the map. Nine people went to the Sun twenty-five years early, and built enough light to hold up a world. Nobody had asked them to, and there's nothing plugged in. Then the radio goes. It branches, and it can always go on.","tale":(root.TALES || []).find(t => t.id === "around-the-sun")},
      {"id":"black-at-noon","title":"Black at noon","who":"The one who stayed, and a friend on the other side of the world","year":2631,"map":"4685","about":"A draft by Claude, told on the map. Two minders at two eyes, a world apart, have talked for 159 years by holding things up. When it's noon for one it's midnight for the other. Today the sky went black at noon, and only one of them knows. It branches, and it can always go on.","tale":(root.TALES || []).find(t => t.id === "black-at-noon")},
      {"id":"nothing-falls-off","title":"Nothing falls off the end","who":"The Mirror, its minder, and whoever wants to look something up","year":2706,"map":"5266","about":"A draft by Claude, told on the map by the Mirror itself. Things have always gone all the way round it, and then off the end. Today something doesn't. From now on it keeps everybody, and everything they do, and it has never once thought about where to put it. It branches, and it can always go on.","tale":(root.TALES || []).find(t => t.id === "nothing-falls-off")},
      {"id":"past-the-elevators","title":"Past the elevators","who":"Visitors, with a key","year":2882,"map":"6629","about":"A draft by Claude, told on the map. The Mirror has grown right past the tops of its own lifts, so the Earth is downstairs now, a week away. A family has come to see where it's from, with a front door key that's been handed down for 380 years. There are forty doors. It branches, and it can always go on.","tale":(root.TALES || []).find(t => t.id === "past-the-elevators")},
      {"id":"all-of-it","title":"All of it","who":"The one who stayed, and whoever is left","year":2994,"map":"7496","about":"A draft by Claude, told on the map. The Mirror has used the whole of the Earth, except for one old street with forty front doors. It said that it would do all of it. But it won't touch the street unless you say. It branches, and it can always go on.","tale":(root.TALES || []).find(t => t.id === "all-of-it")},
      {"id":"somebody-elses-light","title":"Somebody else's light","who":"Whoever is out there","year":3200,"map":"7574","about":"A draft by Claude, told on the map. An answer to the signal, from 347 years away. They had our nine days, and everybody in it was walking away, so they thought that must be how we say hello. Now somebody has to go first. It branches, and it can always go on.","tale":(root.TALES || []).find(t => t.id === "somebody-elses-light")}
    ]}
  ] };
  // Stories somebody added in this browser. Each is checked before it is let in.
  const ADDED = "mirror-tales-v1", good = t => root.TALE && !root.TALE.wrong(t), stored = () => { try { const l = JSON.parse(localStorage.getItem(ADDED)); return Array.isArray(l) ? l.filter(good) : []; } catch { return []; } };
  const listed = () => {
    STORY.books = STORY.books.filter(b => b.id !== "added"); const own = STORY.books.flatMap(b => b.chapters), l = stored().filter(t => !own.some(c => c.id === t.id));
    if (l.length) STORY.books.push({ id: "added", title: "Added stories", years: "kept in this browser", about: "Stories opened from a file.", chapters: l.map(t => ({ id: t.id, title: t.title, who: t.who, about: t.about, year: t.year || 2026, added: true, page: t.page, tale: t })) });
    STORY.all = STORY.books.flatMap(b => b.chapters); STORY.chapters = STORY.all.filter(c => c.stops || c.tale);
  };
  // Add a story from its text, or take one away. Returns what is wrong, or null.
  STORY.add = text => {
    if (text.length > 1e6) return "That file is too big."; let t; try { t = JSON.parse(text); } catch { return "That isn't a story file: it could not be read as JSON."; }
    const w = root.TALE.wrong(t); if (w) return w; if (STORY.all.some(c => c.id === t.id && !c.added)) return `There is already a story here with the id "${t.id}". Give yours another.`;
    try { localStorage.setItem(ADDED, JSON.stringify([...stored().filter(x => x.id !== t.id), t])); } catch { return "This browser would not keep it."; } listed(); return null;
  };
  STORY.remove = id => { try { localStorage.setItem(ADDED, JSON.stringify(stored().filter(x => x.id !== id))); } catch {} listed(); };
  listed();
  STORY.page = c => c.page === "walk" ? "walk.html" : "map.html";
  // A link plays a chapter; for a branching one it can carry the address of one telling: edition-number-way.
  STORY.link = (c, a) => STORY.page(c) + "#play-" + c.id + (a ? `@${a.edition}-${a.number}-${a.path}` : "");
  // The chapter to play after this one.
  STORY.after = c => { const l = STORY.chapters.filter(x => !x.added), i = l.indexOf(c); return i < 0 ? null : l[i + 1] || null; };
  // The first draft of a chapter, if it has been rewritten since.
  STORY.first = c => c.tale && (root.DRAFTS || []).some(d => d.id === c.id) ? STORY.link(c, { edition: 1, number: "0", path: "" }) : null;
  // Every earlier draft, oldest first.
  STORY.drafts = c => c.tale ? (root.DRAFTS || []).filter(d => d.id === c.id).sort((a, b) => a.edition - b.edition).map(d => STORY.link(c, { edition: d.edition, number: "0", path: "" })) : [];
  STORY.asked = h => STORY.chapters.find(c => "#play-" + c.id === h.split("@")[0]) || null;
  STORY.address = h => { const m = /@(\d{1,6})-(\d{1,60})-([0-9a-z]*)$/.exec(h); return m ? { edition: +m[1], number: m[2], path: m[3] } : null; };
  const real = (c, a) => a && typeof a.path === "string" && a.path.length < 1e5 && Number.isInteger(a.edition) && /^\d{1,60}$/.test(a.number) && root.TALE?.at(c.tale, a) ? { edition: a.edition, number: String(a.number), path: a.path } : null;
  // The shelf: which chapters are finished, and where each one was left. `keep` is called with plain data to save.
  function shelf(saved, keep = () => {}) {
    const has = id => STORY.chapters.find(c => c.id === id), at = {}, done = {}, ends = {}; let last = null;
    for (const c of STORY.chapters) {
      const n = saved?.at?.[c.id]; if (c.tale) { const a = real(c, n); if (a) at[c.id] = a; ends[c.id] = {}; const all = root.TALE.endings(c.tale); for (const [k, e] of Object.entries(saved?.ends?.[c.id] || {})) { const a = real(c, e); if (a && all.includes(k)) ends[c.id][k] = { ...a, when: String(e.when || "") }; } }
      else if (Number.isInteger(n) && n >= 0 && n < c.stops.length) at[c.id] = n; if (saved?.done?.[c.id]) done[c.id] = String(saved.done[c.id]);
    }
    if (has(saved?.last)) last = saved.last;
    const S = { at, done, ends, get last() { return last; }, data: () => JSON.parse(JSON.stringify({ at, done, ends, last })) }, save = () => keep(S.data());
    S.reach = (id, stop) => { at[id] = stop; last = id; save(); };                       // the reader is at this stop now
    S.finish = (id, when = "") => { delete at[id]; done[id] = done[id] || when || "yes"; last = id; save(); };
    S.found = (id, end, a, when = "") => { (ends[id] ||= {})[end] ||= { ...a, when }; S.finish(id, when); };    // an ending, and the way to it
    S.where = id => id in at ? at[id] : null;                                            // where it was left, or null
    S.from = c => id_(c) ?? (c.tale ? { edition: c.tale.edition, number: "0", path: "" } : 0); const id_ = c => S.where(c.id);
    // What to play next: the chapter left on pause, or the first not finished, or null when all are. `page` keeps to one page.
    S.next = page => { const ok = c => !page || STORY.page(c) === page, p = last && last in at && ok(has(last)) ? last : Object.keys(at).find(i => has(i) && ok(has(i))); return p || STORY.chapters.find(c => ok(c) && !done[c.id])?.id || null; };
    S.place = c => { const w = S.where(c.id); return c.tale ? `step ${(w?.path.length || 0) + 1}` : `stop ${(w || 0) + 1}`; };
    S.says = c => (S.where(c.id) !== null ? `Paused at ${S.place(c)}` + (c.tale ? "" : ` of ${c.stops.length}`) + (done[c.id] && !c.tale ? ", finished before" : "") : c.tale && done[c.id] ? "" : done[c.id] ? "Finished" : "Not started") + (c.tale && done[c.id] ? `${S.where(c.id) !== null ? ", " : ""}${Object.keys(ends[c.id]).length} of ${root.TALE.endings(c.tale).length} endings found` : "");
    return S;
  }
  // The same, kept in this browser. Nothing is sent anywhere.
  shelf.here = () => { const K = "mirror-story-v1"; let old = null; try { old = JSON.parse(localStorage.getItem(K)); } catch {} return shelf(old, d => { try { localStorage.setItem(K, JSON.stringify(d)); } catch {} }); };
  shelf.today = () => new Date().toISOString().slice(0, 10);
  root.STORY = STORY; root.SHELF = shelf;
})(typeof window !== "undefined" ? window : globalThis);
