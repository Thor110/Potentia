// The story: chapters, and the shelf that remembers them. A chapter is plain data: a list of stops, each a map's number,
// how long to stay, and the words. The map page, Sieve or a book can all use the same list. Add chapters at the end.
(function (root) {
  "use strict";
  const STORY = { format: "mirror-story-v1", space: "mirror-map-v2", title: "The Mirror", chapters: [
    { id: "the-long-building", title: "The long building", about: "The whole plan, from one tunnel to a planet that is all eye. Ten stops.", stops: [
      {"map":"0","stay":7,"say":"This is the Earth, now. One day it could be a mirror."},
      {"map":"883","stay":9,"say":"It starts in one place: old, quiet rock in the middle of Canada. One loop of light, underground. Look into it, and you see your own back."},
      {"map":"2354","stay":9,"say":"The loop is opened, led round the next piece of ground, and closed again. It is always one loop, and it never goes dark."},
      {"map":"2989","stay":10,"say":"It covers the Earth. But it must not shut itself in, so some of the ground is left open. Those are its eyes. They look out, in, and at each other."},
      {"map":"3454","stay":10,"say":"There is no ground left to live on. Elevators go up, and most of the people go with them."},
      {"map":"4685","stay":10,"say":"The Mirror builds upwards, on top of itself. This is the year it reaches space."},
      {"map":"5266","stay":11,"say":"It now grows by more than a light-second every second. From here on it forgets nothing. The oldest thing it can show you is from 2677, for good."},
      {"map":"6629","stay":10,"say":"It has grown past the tops of its own elevators."},
      {"map":"7496","stay":11,"say":"There is no Earth left to build with. The Mirror is twenty-four times as wide as the world it was made from, and lighter than air."},
      {"map":"91013212","stay":11,"say":"It could go another way. Give OLAP a tenth of the digging, and there is room below for everyone. Nobody has to leave."}
    ] },
    { id: "the-one-who-stayed", title: "The one who stayed", about: "A draft by Claude, to try the idea: one life, told from inside. Eight stops.", stops: [
      {"map":"2935","stay":10,"say":"I was seven when the loop came past our house. They let me look in. A girl stood a long way off with her back to me, and when I waved, she waved, seven hours later."},
      {"map":"2989","stay":10,"say":"The day they closed the last gap, everybody cheered. Then everybody looked round for somewhere to stand."},
      {"map":"3206","stay":10,"say":"I got a job at an eye. You keep the glass clean, you write down what it sees. My mother said it was a job for a machine. She was right, but not yet."},
      {"map":"3454","stay":11,"say":"The last lift left on a Tuesday. There was a seat with my name on it. I told them somebody should stay and mind the eye."},
      {"map":"3671","stay":11,"say":"I got old. The Mirror asked if I would like to carry on. It had been building itself for years by then, and it said building me would be no trouble."},
      {"map":"4685","stay":10,"say":"The sky went black at noon this year. We are so high now that there is no air over my eye. I don't miss breathing. I do miss wind."},
      {"map":"5266","stay":11,"say":"Nothing falls off the end any more. I asked for the oldest thing it had kept. It was me, twenty-nine years ago, cleaning the glass."},
      {"map":"7496","stay":12,"say":"The Earth is all used up, and I am still at my eye. Tonight there is a light out there that is not a star. It is signalling. I think they want to see their own backs."}
    ] }
  ] };
  // The shelf: which chapters are finished, and where each one was left. `keep` is called with plain data to save.
  function shelf(saved, keep = () => {}) {
    const has = id => STORY.chapters.find(c => c.id === id), at = {}, done = {}; let last = null;
    for (const c of STORY.chapters) { const n = saved?.at?.[c.id]; if (Number.isInteger(n) && n >= 0 && n < c.stops.length) at[c.id] = n; if (saved?.done?.[c.id]) done[c.id] = String(saved.done[c.id]); }
    if (has(saved?.last)) last = saved.last;
    const S = { at, done, get last() { return last; }, data: () => ({ at: { ...at }, done: { ...done }, last }) }, save = () => keep(S.data());
    S.reach = (id, stop) => { at[id] = stop; last = id; save(); };                       // the reader is at this stop now
    S.finish = (id, when = "") => { delete at[id]; done[id] = done[id] || when || "yes"; last = id; save(); };
    S.where = id => id in at ? at[id] : null;                                            // the stop it was left at, or null
    // What to play next: the chapter left on pause, or the first not finished, or null when all are.
    S.next = () => { const p = last && last in at ? last : Object.keys(at)[0]; return p || STORY.chapters.find(c => !done[c.id])?.id || null; };
    return S;
  }
  root.STORY = STORY; root.SHELF = shelf;
})(typeof window !== "undefined" ? window : globalThis);
