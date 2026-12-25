// The first drafts, word for word, from before each book was read through (book two, 23 December 2026; books one and three, 25
// December 2026) or changed since. Then the second drafts, from before the Mirror had a
// hundred colours (25 December 2026). An address that begins with the draft's edition still plays it. The Story page has a link to each. Nothing here changes again.
(typeof window !== "undefined" ? window : globalThis).DRAFTS = [
{
 "format": "mirror-tale-v1",
 "id": "room-below",
 "edition": 1,
 "title": "Room below",
 "who": "A family who can't agree, and everyone who comes after them",
 "about": "One vote each: how much of the digging goes to the Mirror, and how much to room for people. You cast the last one. Then somebody has to live in it.",
 "year": 2031,
 "start": "leaflet",
 "on": "Go on: {kid}, years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "other": [
   "Sam",
   "Ines",
   "Marek",
   "Priya",
   "Leif",
   "Ruth",
   "Osman",
   "Clara",
   "Jin",
   "Dario",
   "Nell",
   "Farid",
   "Greta",
   "Mateus",
   "Yuki",
   "Bea",
   "Anton",
   "Sefa",
   "Louis",
   "Marta"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle",
   "my big sister",
   "the lodger"
  ],
  "thing": [
   "the piano",
   "the good table",
   "the canoe",
   "the dog's sofa",
   "the grandfather clock",
   "the lemon tree",
   "the green armchair",
   "the train set",
   "the big mirror from the hall",
   "the bread oven",
   "the fish tank",
   "the billiard table"
  ],
  "work": [
   "a baker",
   "a bus driver",
   "a dentist",
   "a piano tuner",
   "a teacher",
   "a plumber",
   "a gardener",
   "a clock mender",
   "a postman",
   "a cook",
   "a lighthouse keeper",
   "a nurse",
   "a sign painter",
   "a beekeeper"
  ],
  "place": [
   "in Kouvola",
   "in Leeds",
   "in Dakar",
   "in Winnipeg",
   "in Osaka",
   "in Recife",
   "in Tromsø",
   "in Pune",
   "in Hobart",
   "in Cork",
   "in Gdańsk",
   "in Valparaíso",
   "in Busan",
   "in Accra",
   "in Tbilisi",
   "in Porto"
  ]
 },
 "knots": {
  "leaflet": {
   "year": 2031,
   "say": "The leaflet came with the pizza menus. One vote each. How much of the digging should go to the Mirror, and how much to making room for people below?",
   "to": "table"
  },
  "table": {
   "say": "{old} wanted every spade of it for the Mirror. “Somebody ought to see as far back as you can see.” {other} wanted a floor and a door for everyone. {kid} wanted to know if {thing} would fit.",
   "to": "level"
  },
  "level": {
   "say": "By bedtime the whole world had voted, and it was level. One street was still to come. It was ours, {place}. They had all stopped talking and were looking at me.",
   "choose": [
    {
     "say": "All of it for the Mirror",
     "set": {
      "share": 1000
     },
     "to": "said-all"
    },
    {
     "say": "A little for people: one part in 200",
     "set": {
      "share": 995
     },
     "to": "said-little"
    },
    {
     "say": "One part in 50 for people",
     "set": {
      "share": 980
     },
     "to": "said-enough"
    },
    {
     "say": "Half each",
     "set": {
      "share": 500
     },
     "to": "said-half"
    },
    {
     "say": "All of it for people. No Mirror",
     "set": {
      "share": 0
     },
     "to": "said-none"
    }
   ]
  },
  "said-all": {
   "say": "{old} cheered. {other} did the washing up, loudly. It would be hundreds of years before it mattered, so we all had pudding.",
   "to": "b-all"
  },
  "said-little": {
   "say": "It sounded kind, and it sounded cheap. {other} asked if one in 200 would be enough. Nobody at the table knew, so somebody changed the subject.",
   "to": "b-little"
  },
  "said-enough": {
   "say": "{other} had worked it out on the back of the leaflet, and thought it would be enough. Just. {old} said that was a lot of sums for a pizza menu.",
   "to": "b-enough"
  },
  "said-half": {
   "say": "Half each. Nobody was happy, so it was probably fair. {kid} went to measure {thing}.",
   "to": "b-half"
  },
  "said-none": {
   "say": "{old} folded the leaflet up very small and never talked about it again, except at Christmas.",
   "to": "b-none"
  },
  "b-all": {
   "next": true,
   "year": 2400,
   "say": "That was three hundred and sixty-nine years ago. I am what came after. The loop has reached our street, {place}. It holds {light} of light, it is the best thing anyone ever made, and it needs the house.",
   "to": "all-2"
  },
  "all-2": {
   "year": 2415,
   "say": "Now there is no ground left at all. There are lifts, and there is a seat for each of us. {thing} is over the weight. {kid} has packed. {old} hasn't.",
   "choose": [
    {
     "say": "Everybody goes",
     "set": {
      "where": "away"
     },
     "then": "We went up together. {kid} had the window. It took a week, and nobody spoke until the Earth was small enough to be a thing instead of a place.",
     "end": "Everybody goes"
    },
    {
     "say": "I'll stay, and mind an eye",
     "set": {
      "where": "above"
     },
     "then": "They need somebody to keep the glass clean. {kid} said I could wave, and they would look. I have waved every night since. I'm told it takes no time at all to get there.",
     "end": "Somebody stays"
    },
    {
     "say": "{old} won't go, so none of us will",
     "set": {
      "where": "above"
     },
     "then": "They built round us. It was quite polite about it. There's a house on top of the Mirror now, with {thing} in it, and a light in the window.",
     "end": "The house on top"
    }
   ]
  },
  "b-little": {
   "next": true,
   "year": 2411,
   "say": "The letter says there is room below for {homes} in every hundred of us. They meant well, at that table. The rest of the ground goes to the loop next year. Our envelope has come. {kid} is holding it up to the light.",
   "choose": [
    {
     "say": "Open it",
     "to": "envelope"
    },
    {
     "say": "Give it away without looking",
     "set": {
      "where": "away"
     },
     "then": "I put it through next door's letterbox. They have a new baby, and {thing} would never have fitted anyway. We went up in the lifts. I still don't know what it said.",
     "end": "The envelope"
    }
   ]
  },
  "envelope": {
   "say": "It's a yes. It's a yes for three, and there are four of us. {other} read it twice. {old} said, “Well, that's easy, then,” and went to look for a coat.",
   "choose": [
    {
     "say": "Let {old} go up alone",
     "set": {
      "where": "below"
     },
     "then": "We waved from the bottom of the shaft until the lift was too small to see. We have a warm room, and a good door, and a chair nobody sits in.",
     "end": "Room for three"
    },
    {
     "say": "All four of us go up",
     "set": {
      "where": "away"
     },
     "then": "Three beds went to somebody we never met. {old} said it was the silliest thing we had ever done, and held on to my sleeve all the way to the top.",
     "end": "Four seats"
    },
    {
     "say": "Four of us go down, and we don't tell anyone",
     "set": {
      "where": "below"
     },
     "then": "{old} lives behind {thing}. Everyone on our corridor knows. Everyone on our corridor has somebody behind something.",
     "end": "Somebody behind something"
    }
   ]
  },
  "b-enough": {
   "next": true,
   "year": 2412,
   "say": "It was close. The last room below was finished with a few years to spare, and this summer the loop closed over the last of the ground. There's a door for everybody who ever needed one. Ours is number 4,011, and it's blue.",
   "choose": [
    {
     "say": "Go down, and shut it behind us",
     "set": {
      "where": "below"
     },
     "then": "It shut with a very good click. {kid} opened it and shut it eleven times. {thing} went in sideways. Above us is the longest thing in the world, and we could hear the kettle.",
     "end": "Number 4,011"
    },
    {
     "say": "Live below, but work up on the loop",
     "set": {
      "where": "above"
     },
     "then": "I go up in the morning and mind an eye, and come down at night. {kid} asks what I saw. I say, “Us, mostly.”",
     "end": "Us, mostly"
    }
   ]
  },
  "b-half": {
   "next": true,
   "year": 2400,
   "say": "There was room for everybody long before I was born. The loop only ever got half the ground, so one day it will have to stop. People say it knows. It has started going slowly round the pretty places.",
   "choose": [
    {
     "say": "Offer it our half",
     "set": {
      "where": "away"
     },
     "then": "Everyone below had to agree, and in the end only our corridor did. So we went up, and gave it one corridor. I'm told you can see the place. It's a small gold kink, {place}.",
     "end": "One corridor"
    },
    {
     "say": "Keep our half",
     "set": {
      "where": "below"
     },
     "then": "We kept it. A thing can be big enough. {kid} goes and pats the wall sometimes, where the loop turns round.",
     "end": "Big enough"
    }
   ]
  },
  "b-none": {
   "next": true,
   "year": 2400,
   "say": "There is no Mirror. It's in the history book, on a page called Things We Nearly Did. {kid} found it, and has been quiet for two days, and now there are eleven bathroom mirrors in the corridor.",
   "choose": [
    {
     "say": "Help",
     "set": {
      "where": "below"
     },
     "then": "We were up till three. Then {kid} stood at one end and looked, and there at the other end, very small, was the back of a head. “That's me,” said {kid}. “I'm over there.”",
     "end": "Eleven bathroom mirrors"
    },
    {
     "say": "Take them back to the bathrooms",
     "set": {
      "where": "below"
     },
     "then": "I took them back. I kept one, I don't know why. It hangs facing the wall, so that whatever is in it can have some peace.",
     "end": "The one I kept"
    }
   ]
  },
  "l-window": {
   "later": true,
   "when": {
    "where": [
     "below"
    ],
    "mirror": true
   },
   "say": "I'm {kid}'s, and I grew up below. Once a year they let us up to look into the loop. We queued for two days. When it was my turn there was somebody's back in it, and I knew the coat.",
   "choose": [
    {
     "say": "Wave",
     "then": "You can't wave at somebody's back. I did it anyway. In {light} or so it will come round, and somebody will be looking at mine.",
     "end": "I knew the coat"
    },
    {
     "say": "Go home and ask about the coat",
     "then": "It was in a box, under {thing}. It fits me. I'm wearing it next year.",
     "end": "The coat in the box"
    }
   ]
  },
  "l-damp": {
   "later": true,
   "when": {
    "where": [
     "below"
    ]
   },
   "say": "I'm {work}, and we live quite a long way down. There's a damp patch on our ceiling in the shape of a country that isn't there any more. {old} says to paint over it.",
   "choose": [
    {
     "say": "Paint over it",
     "then": "I painted over it. It came back in a month, with an extra island.",
     "end": "An extra island"
    },
    {
     "say": "Put a frame round it",
     "then": "People come to see it now. One old man cried, and showed us with his finger where his family's house would be.",
     "end": "The country on the ceiling"
    }
   ]
  },
  "l-train": {
   "later": true,
   "when": {
    "where": [
     "below"
    ]
   },
   "say": "When enough of the trains go the same way, the whole Earth turns a hair slower. Tonight they are doing it on purpose, to make one day long enough for everybody to finish. {other} has saved me a seat.",
   "choose": [
    {
     "say": "Ride",
     "then": "Eight billion of us went round and round, and the clocks said it helped by less than a blink. It was the best night of my life. I still haven't finished.",
     "end": "A hair slower"
    },
    {
     "say": "Stay in and finish",
     "then": "I was {work} for forty years, and that is the only night I ever caught up. It was very quiet. I wished I'd gone.",
     "end": "All caught up"
    }
   ]
  },
  "l-outside": {
   "later": true,
   "when": {
    "where": [
     "below"
    ]
   },
   "say": "{kid} is sixteen, and wants to go and live outside. I said there isn't much outside left. {kid} said, “Then somebody should be using it.”",
   "choose": [
    {
     "say": "Help {kid} pack",
     "set": {
      "where": "above"
     },
     "then": "There was a lot of string. We carried {thing} up nine hundred steps. {kid} writes that it's windy, and that you can see the whole sky at once, and that we should have been told.",
     "end": "We should have been told"
    },
    {
     "say": "Say no",
     "then": "I said no. {kid} drew a window on the wall instead, and draws the weather in it every morning. It's nearly always right.",
     "end": "The weather on the wall"
    }
   ]
  },
  "l-museum": {
   "later": true,
   "when": {
    "where": [
     "below"
    ],
    "mirror": false
   },
   "say": "I work in the Museum of Things We Nearly Did. The Mirror has the biggest room, and it's empty, to show you the size. {kid} asked me what it would have been for.",
   "choose": [
    {
     "say": "“To see behind you”",
     "then": "{kid} thought about it, then turned round quickly. “There,” said {kid}. “Done.”",
     "end": "Done"
    },
    {
     "say": "“I don't think they ever said”",
     "then": "“That's the best reason,” said {kid}, and lay down in the middle of the empty floor to see how it felt.",
     "end": "The empty room"
    }
   ]
  },
  "l-plans": {
   "later": true,
   "when": {
    "where": [
     "below"
    ],
    "mirror": false
   },
   "say": "They have found the plans for the Mirror behind {thing}, in a flat that belonged to somebody's great-great-somebody, {place}. People want to vote again. It's nearly level. They're waiting for our street.",
   "choose": [
    {
     "say": "Build it, then",
     "set": {
      "share": 500
     },
     "then": "Somebody had to. It's late, and it only gets half. But there's a hole in the ground now where there wasn't one, and you can see from here how fast it's going.",
     "end": "Voted again"
    },
    {
     "say": "Leave it nearly done",
     "then": "I voted no. Then I went round the corner and stood where nobody could see me, and looked over my shoulder for quite a long time.",
     "end": "Over my shoulder"
    }
   ]
  },
  "a-street": {
   "later": true,
   "when": {
    "where": [
     "away"
    ]
   },
   "say": "We are so far out now that the light from Earth is older than I am. I have a small telescope and a map, and I have found our street, {place}. {old} is outside, putting out the bins.",
   "choose": [
    {
     "say": "Keep watching",
     "then": "I watch most nights. I know what happens next. I've been told the whole story. But you should see how carefully it's done.",
     "end": "Putting out the bins"
    },
    {
     "say": "Turn the telescope round",
     "then": "The other way there's nobody at all, yet. I put {kid} on the stool and said, “You have a go. Shout if anyone waves.”",
     "end": "The other way"
    }
   ]
  },
  "a-back": {
   "later": true,
   "when": {
    "where": [
     "away"
    ]
   },
   "say": "There's a ship going back. Not many people want it. {kid} has never seen the Earth, and says it can't really be all that round. There are two seats, and I'm {work}, and they need one.",
   "choose": [
    {
     "say": "Take them",
     "set": {
      "where": "above"
     },
     "then": "It was all that round. {kid} walked about on it for an hour with both arms out, in case.",
     "end": "All that round"
    },
    {
     "say": "Send {thing} instead",
     "then": "It had come from there, and it had never liked it here. They wrote to say it had arrived, and that somebody was using it.",
     "end": "It arrived"
    }
   ]
  },
  "a-word": {
   "later": true,
   "when": {
    "where": [
     "away"
    ]
   },
   "say": "{kid} came home from school with a list of Earth words nobody uses. Kerb. Puddle. Upstairs. “What's a draught?” said {kid}. I tried to think how you would show somebody a draught.",
   "choose": [
    {
     "say": "Try to make one",
     "then": "It took two fans and the corridor door. {kid} stood in it with closed eyes. “And you had these for nothing?”",
     "end": "A draught"
    },
    {
     "say": "“It's what gets in”",
     "then": "{kid} wrote that down. Under it, for homework, the teacher has put: good, but what did you do about it?",
     "end": "What gets in"
    }
   ]
  },
  "a-signal": {
   "later": true,
   "when": {
    "where": [
     "away"
    ],
    "mirror": true,
    "from": 2502
   },
   "say": "The Mirror has opened, and the signal has reached us. It's everybody. Everybody it ever saw, from behind, walking away. The whole town stopped to look for people they knew.",
   "choose": [
    {
     "say": "Look for mine",
     "then": "I found {other}, by the walk. Forty seconds, crossing a room. I have watched it so often that I walk like that now.",
     "end": "By the walk"
    },
    {
     "say": "Watch the strangers",
     "then": "Everyone else had somebody to look for. So I watched the ones that nobody shouted for. There were a lot. I shouted.",
     "end": "The ones nobody shouted for"
    }
   ]
  },
  "u-knock": {
   "later": true,
   "when": {
    "where": [
     "above"
    ]
   },
   "say": "I live up here now, on top, and look after what's to look after. Nobody comes. Tonight somebody knocked. I'd forgotten which way the door opened.",
   "choose": [
    {
     "say": "Let them in",
     "then": "It was {other}, from the next light along, eleven days' walk. The kettle had broken. We've been neighbours for thirty years, it turns out.",
     "end": "Eleven days' walk"
    },
    {
     "say": "Ask who it is, first",
     "then": "“I don't know how to answer that,” said a voice. “I used to be {work}.” So I put the kettle on, because one of us might want it.",
     "end": "Used to be"
    }
   ]
  },
  "u-offer": {
   "later": true,
   "when": {
    "where": [
     "above"
    ],
    "mirror": true
   },
   "say": "The Mirror knows my knees are bad. It has been building itself for a long time now, and it says building me would be no trouble. I'd keep my own thoughts. It would just be the rest.",
   "choose": [
    {
     "say": "Say yes",
     "set": {
      "where": "mirror"
     },
     "then": "It started with the knees. By spring I couldn't find the place where I stopped. I still hum when I'm cleaning. It has started humming too.",
     "end": "No trouble"
    },
    {
     "say": "Say no, thank you",
     "then": "It said it quite understood, and would I mind if it kept a copy of the way I say good morning. {kid} says it does me very well.",
     "end": "The way I say good morning"
    }
   ]
  },
  "u-lamp": {
   "later": true,
   "when": {
    "where": [
     "above"
    ]
   },
   "say": "Every night at nine I flash my lamp, and every night somebody on the far side of the dark flashes back. Tonight there was nothing. I waited till ten. {kid} is asleep. It's a long way in the cold.",
   "choose": [
    {
     "say": "Go",
     "then": "It took me nine days. The bulb had gone. “You walked,” said {other}, “for a bulb?” I had brought three.",
     "end": "Three bulbs"
    },
    {
     "say": "Keep flashing",
     "then": "I kept on, every night, for most of a year. Then one night, at nine, somebody flashed back. It was a different hand. You can tell. I flashed: hello.",
     "end": "A different hand"
    }
   ]
  },
  "m-one": {
   "later": true,
   "when": {
    "where": [
     "mirror"
    ]
   },
   "say": "A hundred years go by quite fast when you're this long. I have kept everything I ever saw. Today I noticed that I'd stopped looking at one part of it. It's a kitchen. There's a leaflet on the table.",
   "choose": [
    {
     "say": "Look",
     "then": "There they all were. Somebody was about to say something. I know what it was, of course. I let them say it anyway, and everyone at the table looked round, straight at me.",
     "end": "Straight at me"
    },
    {
     "say": "Leave them be",
     "then": "I built a bend round it, so that the light goes quietly there. Nobody would notice. It's the only kindness I've ever done that made me longer.",
     "end": "A quiet bend"
    }
   ]
  },
  "m-child": {
   "later": true,
   "when": {
    "where": [
     "mirror"
    ]
   },
   "say": "A child has come to look at me. That doesn't happen now. It's {kid}, who has been told I used to be a person, and has walked all round me looking for the place where you would say hello.",
   "choose": [
    {
     "say": "Say it first",
     "then": "“Hello,” I said, all the way round. {kid} jumped, then shouted it back, and then ran as fast as possible to see if it could be beaten to the other side.",
     "end": "All the way round"
    },
    {
     "say": "Show {kid} something",
     "then": "I showed {kid} somebody the same size, a long time ago, looking for me in the same place. They both put a hand up. It wasn't even a trick.",
     "end": "The same size"
    }
   ]
  },
  "m-forget": {
   "later": true,
   "when": {
    "where": [
     "mirror"
    ],
    "from": 2706
   },
   "say": "I can't forget anything now. I grow too fast for it. I asked if I could, just one thing, to see what it was like. It would have to be let out of the far end, and never come back.",
   "choose": [
    {
     "say": "Let out something bad",
     "then": "I chose carefully, and I let it go. I know that it was the right thing. I don't know what it was.",
     "end": "Something bad"
    },
    {
     "say": "Let out something good",
     "then": "I sent out one good morning, {place}, with the windows open. It's out there now, going along. Somebody will get it.",
     "end": "Something good"
    }
   ]
  },
  "f-dig": {
   "later": true,
   "when": {
    "where": [
     "below",
     "above",
     "away"
    ],
    "from": 2700
   },
   "say": "We dug something up. It's flat, it's made of paper, and somebody has folded it very small. On one side there's a kind of round food with things on it. On the other side there's a question.",
   "choose": [
    {
     "say": "Answer it",
     "then": "It took the whole town a week, and it came out level. There was one street still to come. We all looked at {kid}.",
     "end": "One street still to come"
    },
    {
     "say": "Order the food",
     "then": "There was nobody to order it from, so {other} had a go at making it. It was terrible. We've had it every Friday since.",
     "end": "Every Friday since"
    }
   ]
  },
  "f-born": {
   "later": true,
   "when": {
    "where": [
     "below",
     "above",
     "away"
    ]
   },
   "say": "{kid} was born tonight, while everybody was arguing about something. I can't remember what it was now. It was very important. It had been going on for years.",
   "choose": [
    {
     "say": "Tell {kid} about it",
     "then": "I did my best. I said there'd been a table once, and a leaflet, and everyone had wanted something different, and they'd all been right. {kid} fell asleep at the part about the pudding.",
     "end": "The part about the pudding"
    },
    {
     "say": "Let {kid} sleep",
     "then": "There'll be another vote. There always is. But the lamp was on, and {thing} was in its place, and for an hour or so nobody wanted anything.",
     "end": "For an hour or so"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "the-last-lift",
 "edition": 1,
 "title": "The last lift",
 "who": "A lift operator, and whoever comes after",
 "about": "The last trip up from the Earth. There are empty seats, and a list of the people who said they would come.",
 "year": 2501,
 "start": "bell",
 "on": "Go on: {kid}, years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "left": [
   "Marek",
   "Clara",
   "Osman",
   "Ruth",
   "Jin",
   "Greta",
   "Farid",
   "Nell",
   "Dario",
   "Yuki",
   "Mateus",
   "Sefa",
   "Louis",
   "Priya",
   "Anton",
   "Ines"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle"
  ],
  "thing": [
   "the piano",
   "a lemon tree",
   "the good armchair",
   "somebody's tuba",
   "a wardrobe",
   "the billiard table",
   "a rowing boat",
   "a very large cheese",
   "the church bell",
   "a stuffed bear"
  ]
 },
 "knots": {
  "bell": {
   "say": "I'm the lift operator. There isn't much to it. You shut the door, you press up, and a week later you open it again. People say, “Is that all you do?” and I say, “No, I do down as well.”",
   "to": "weigh"
  },
  "weigh": {
   "say": "By the first night you weigh half what you did. By the end of the week you weigh nothing, and neither does {thing}. I've done it for twenty-nine years. In a straight line I'd be a third of the way to the Sun.",
   "to": "last"
  },
  "last": {
   "say": "This is the last one. After this the Mirror gets on with it by itself. There are thirty seats in my lift, and nineteen people on the platform, and I've been given a list.",
   "to": "list"
  },
  "list": {
   "say": "It's the ones who said they'd come, and haven't. Eleven names. You're supposed to read them out three times, and then shut the door. I did it twice. Then I had to go and look at something in the corner for a bit.",
   "choose": [
    {
     "say": "Read them a third time",
     "to": "third"
    },
    {
     "say": "Go and look for them",
     "to": "look"
    },
    {
     "say": "Shut the door",
     "to": "shut"
    }
   ]
  },
  "third": {
   "say": "“{left},” I said, for the third time, and a voice said, “Here.” It was {kid}, who is seven, and isn't {left}. “I didn't like it that nobody answered,” said {kid}.",
   "choose": [
    {
     "say": "Tick {left} off",
     "set": {
      "where": "up"
     },
     "then": "I ticked it. Then somebody at the back answered for the next one, and it went all along the queue. Nineteen people, and every name on my list was there. I have never shut a door so gently.",
     "end": "All present"
    },
    {
     "say": "“Do you know where {left} is?”",
     "then": "“At work,” said {kid}, and pointed. You could see it from the platform, if you knew where to look. A long way off, somebody was up a ladder with a cloth, cleaning the glass. They'd started at the left. They had most of it still to do.",
     "to": "door"
    }
   ]
  },
  "door": {
   "say": "So there I was, with one hand on the door. The lift goes up whether I'm in it or not. I've never told anybody that.",
   "choose": [
    {
     "say": "Go up with them",
     "set": {
      "where": "up"
     },
     "then": "At the top they all floated out, and laughed, and cried, and bumped into each other. I went round with the little net, for the crumbs and the gloves. Then there was nobody to go down for. I stood there holding the net.",
     "end": "The little net"
    },
    {
     "say": "Send it up, and stay",
     "set": {
      "where": "down"
     },
     "then": "I pressed up, and stepped out backwards. Nineteen faces. The last thing I heard was {kid}, being me. “Mind the doors,” said {kid}. Then it was very quiet, and I went to see if {left} wanted somebody to hold the ladder.",
     "end": "Mind the doors"
    },
    {
     "say": "Go up, then come back down",
     "set": {
      "where": "lift"
     },
     "then": "They told me to lock it at the top. I came down again. It's a long week with nobody in it, and you get heavier every day, until you're only as heavy as you ever were. {left} was on the platform, with two cups.",
     "end": "Two cups"
    }
   ]
  },
  "look": {
   "say": "I gave myself an hour. {left}'s door was open, and the kettle was warm, and there was a note on the table. It was for me. It said: you always go back down for the next lot. Has anyone ever asked if you'd like a seat?",
   "choose": [
    {
     "say": "Take a seat",
     "set": {
      "where": "up"
     },
     "then": "I sat down. In twenty-nine years I had never once sat down in it. {kid} pressed the button. It turns out that when you're sitting, you can see the whole way out.",
     "end": "The whole way out"
    },
    {
     "say": "Wait for {left}",
     "set": {
      "where": "down"
     },
     "then": "{left} came in with the washing. “Oh,” said {left}. “You were meant to read that and go.” So we had the tea. Through the window we watched the lift leave without me, exactly on time. I was quite proud of it.",
     "end": "Exactly on time"
    }
   ]
  },
  "shut": {
   "say": "I shut it. It shuts with a thump that sounds like somebody saying “Well.” Eleven empty seats. For two days nobody would look at them. By the third day, people were putting their coats on them, and saying sorry.",
   "to": "night"
  },
  "night": {
   "say": "On the fourth night {kid} couldn't sleep, and came to sit up with me. The Earth was right underneath us, shining all over, with eleven people on it that we knew of. “Does it know we've gone?” said {kid}.",
   "choose": [
    {
     "say": "“It can still see us”",
     "set": {
      "where": "up"
     },
     "then": "“We're still in there,” I said. “All of us, in the queue, going round. It'll be {light} before it runs out of us.” {kid} thought about it. “So we haven't gone yet,” said {kid}, and went straight to sleep.",
     "end": "We haven't gone yet"
    },
    {
     "say": "“I don't think it minds”",
     "set": {
      "where": "up"
     },
     "then": "“I would,” said {kid}, and put one hand flat on the window, the way you do with a horse. I did the other side. We went up like that for a good while.",
     "end": "The way you do with a horse"
    }
   ]
  },
  "u-job": {
   "later": true,
   "when": {
    "where": [
     "up"
    ]
   },
   "say": "There isn't any down out here, so there aren't any lifts. {kid} has to do a talk about what the family used to do. I said that one of us opened a door. “What was behind it?” said {kid}.",
   "choose": [
    {
     "say": "“One week the Earth, one week the sky”",
     "then": "{kid} told the whole school. I had a letter from the teacher. They would like us to come in on Thursday, and could we please bring the door.",
     "end": "Bring the door"
    },
    {
     "say": "“People”",
     "then": "“Every time?” said {kid}. Every time, I said. You'd open it, and there would be people. “That's the best job there is,” said {kid}. We'd always just called it up and down.",
     "end": "Up and down"
    }
   ]
  },
  "u-names": {
   "later": true,
   "when": {
    "where": [
     "up"
    ]
   },
   "say": "We've still got the list. On the day, every year, we read it out before supper. Eleven names, three times, with a gap after each. Nobody knows any more who they were. We just know how long the gap is.",
   "choose": [
    {
     "say": "Leave the gap",
     "then": "This year there was a guest, and nobody had explained. “{left}?” we said, and a voice said, “Yes?” It's quite a common name. The supper went cold. Nobody minded at all.",
     "end": "Quite a common name"
    },
    {
     "say": "Add a name",
     "then": "I wrote {old} at the bottom, by name, in my best writing. So it's twelve now. The gap is just as long as the others. It isn't as quiet.",
     "end": "Twelve now"
    }
   ]
  },
  "u-visit": {
   "later": true,
   "when": {
    "where": [
     "up"
    ],
    "to": 2881
   },
   "say": "The old lift is still there at the top, and you can go and stand in it. {kid} pressed up, and nothing happened, because there isn't any more up. Then {kid} pressed down, and a light came on.",
   "choose": [
    {
     "say": "Let it go",
     "set": {
      "where": "lift"
     },
     "then": "It went down with nobody in it. We waited two weeks. When it came back there was a cake on one of the seats, with a slice gone, and a card. It said: we didn't like to start without you, but it was a week.",
     "end": "With a slice gone"
    },
    {
     "say": "“It's only being polite”",
     "then": "I took {kid}'s finger off the button. All the way home, {kid} was only being polite too: to the door, and the soup, and the dark.",
     "end": "Only being polite"
    }
   ]
  },
  "d-bus": {
   "later": true,
   "when": {
    "where": [
     "down"
    ]
   },
   "say": "There were a dozen of us who stayed, round here. There are sixty now, and a bus. It doesn't go anywhere you couldn't walk to. {old} drives it. I think people mostly ride it to be taken somewhere.",
   "choose": [
    {
     "say": "Ride to the end",
     "then": "At the last stop {old} opened the doors and said, “All change, please.” Nobody got off. Nobody ever has. So {old} shut them again, and took us home, and everybody said thank you.",
     "end": "All change, please"
    },
    {
     "say": "Ask to drive",
     "then": "{old} let me. I shut the doors, and looked up at the little mirror, and there they all were, facing forwards with their bags on their knees, not worried in the least. I've never been so careful.",
     "end": "Not worried in the least"
    }
   ]
  },
  "d-platform": {
   "later": true,
   "when": {
    "where": [
     "down",
     "lift"
    ],
    "to": 2881
   },
   "say": "I sweep the platform. Nothing's due. But you would want it swept. This morning I stopped in the middle, because the rope was humming.",
   "choose": [
    {
     "say": "Put the kettle on",
     "then": "I got out thirty cups, because that's how many it holds. It came in, and the door opened, and there was one person, very old, with one bag. “I hope I haven't kept you,” they said.",
     "end": "Thirty cups"
    },
    {
     "say": "Stand well back, as it says",
     "then": "There was nobody in it. There was a box, with washing in it, clean and folded, the old sort. And a note pinned on the top: found these up here. We think they're yours. Sorry it took so long.",
     "end": "Sorry it took so long"
    }
   ]
  },
  "d-after": {
   "later": true,
   "when": {
    "where": [
     "down"
    ],
    "mirror": true
   },
   "say": "The Mirror asked me about the lifts. It watched them all go up, thousands and thousands of times. It says it understands the going. It would like to know about the person who held the door.",
   "choose": [
    {
     "say": "Show it",
     "then": "I found a door, and opened it, and stood to one side. “After you,” I said. It was nine days before anything happened. Then, very slightly, all the way round the world, it moved over.",
     "end": "After you"
    },
    {
     "say": "“You could try it”",
     "set": {
      "where": "mirror"
     },
     "then": "It said that it would like to, but that it had never been anybody. I said I had, and I was getting tired of the stairs. So we came to an arrangement. I still say “mind the doors”. It's just that now they're all mine.",
     "end": "An arrangement"
    }
   ]
  },
  "l-ask": {
   "later": true,
   "when": {
    "where": [
     "lift"
    ],
    "to": 2881
   },
   "say": "I run the lift now. One up, one down, and hardly anybody in it. You'd think it would be lonely. But everybody who does get in has a week to spare, and a reason.",
   "choose": [
    {
     "say": "Ask what the reason is",
     "then": "“I left something in a drawer,” the man said. He told me what it was on the Thursday. It wasn't much, and he'd gone all that way. I went home and looked in all of my drawers.",
     "end": "In a drawer"
    },
    {
     "say": "Don't ask",
     "then": "We talked about soup. Seven days, and I'd say we covered it. At the top she shook my hand and said, “You're the only one who hasn't asked.” I still wonder. I know a great deal about soup.",
     "end": "A great deal about soup"
    }
   ]
  },
  "l-pass": {
   "later": true,
   "when": {
    "where": [
     "lift"
    ],
    "to": 2881
   },
   "say": "Halfway, the lift going up goes past the lift coming down. You get about a quarter of a second. I've known the other operator for twenty years, and that comes to four minutes.",
   "choose": [
    {
     "say": "Hold up a sign",
     "then": "Mine said HOW ARE YOU. It was a week before I got the answer. It said FINE, HOW ARE YOU. I had a cold by then. I've put NOT BAD, because I'll be over it by the time it gets read.",
     "end": "Not bad"
    },
    {
     "say": "Stop the lift",
     "then": "You're not supposed to. But the other one had stopped as well. So there we were, level, two windows, in the middle of nothing at all. We couldn't think of a thing to say. We were there for ages.",
     "end": "Level"
    }
   ]
  },
  "m-names": {
   "later": true,
   "when": {
    "where": [
     "mirror"
    ]
   },
   "say": "Somebody a long way off has sent me a list of names, and wants to know if I've got them. There are eleven. I've got all of them. I've got one up a ladder, with a cloth, doing my glass.",
   "choose": [
    {
     "say": "Send them back",
     "then": "I sent every one, going about their day. After a very long time there was an answer. It said: thank you. We've been leaving a gap for them. We didn't know that they were busy.",
     "end": "They were busy"
    },
    {
     "say": "Ask who wants to know",
     "then": "“Nobody special,” they said. “We read them out every year, and then we have our supper. This year somebody said, has anyone ever waited for the answer?”",
     "end": "Has anyone ever waited"
    }
   ]
  },
  "m-inside": {
   "later": true,
   "when": {
    "where": [
     "mirror"
    ],
    "from": 2882
   },
   "say": "I've grown past the tops of the lifts. They're inside me now, still standing up, like pencils in a pocket. In one of them, somebody left the light on.",
   "choose": [
    {
     "say": "Leave it on",
     "then": "I went round it. It isn't useful. It's a small lit room, with thirty seats, and it's in the way of everything. If anyone should ever want to go up, I know exactly where it is.",
     "end": "If anyone should ever want to go up"
    },
    {
     "say": "See who was the last to use it",
     "then": "It was nobody important. They looked round, and picked a crumb off a seat, and went to turn off the light, and then they thought better of it. I have the whole history of the world in here. I watch that quite a lot.",
     "end": "Thought better of it"
    }
   ]
  },
  "n-button": {
   "later": true,
   "when": {
    "where": [
     "up",
     "down",
     "lift"
    ]
   },
   "say": "{kid} has found a button. It isn't joined to anything. There's an arrow on it, pointing up, and you can only just see it, because somebody's thumb has nearly worn it away.",
   "choose": [
    {
     "say": "Press it",
     "then": "“What floor?” I said. I don't know why. It's what we say in our family. {kid} looked at me, and looked at the button, and gave it some thought. “All of them,” said {kid}.",
     "end": "All of them"
    },
    {
     "say": "Put it in the drawer",
     "then": "It lives in the drawer with the string and the good scissors. I don't look at it. But whenever I shut that drawer, very quietly, I hear myself say, “Going up.”",
     "end": "Going up"
    }
   ]
  },
  "n-last": {
   "later": true,
   "when": {
    "where": [
     "up",
     "down",
     "lift"
    ]
   },
   "say": "They're having the last one of something again. The last loaf of the old sort, I think, or the last boat. We always go. {old} says that most last ones happen while you're looking for your shoes, so you should go to the ones they tell you about.",
   "choose": [
    {
     "say": "Stay to the very end",
     "then": "A man came out and turned the sign round, and everyone clapped. Then {kid} asked him what time it opened in the morning. He said he would go and find out.",
     "end": "What time it opens"
    },
    {
     "say": "Leave just before",
     "then": "I like to go just before the end. Then it's still going on, as far as I know. I've got a lot of things still going on, as far as I know.",
     "end": "As far as I know"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "the-signal",
 "edition": 1,
 "title": "The signal",
 "who": "Everyone who left, in front of one wall",
 "about": "The loop opens, and the last nine days of the Earth play out into space. A long way off, a town gets its chairs out.",
 "year": 2502,
 "start": "opens",
 "on": "Go on: {kid}, years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "left": [
   "Marek",
   "Clara",
   "Osman",
   "Ruth",
   "Jin",
   "Greta",
   "Farid",
   "Nell",
   "Dario",
   "Yuki",
   "Mateus",
   "Sefa",
   "Louis",
   "Priya",
   "Anton",
   "Ines"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle"
  ],
  "food": [
   "soup",
   "sandwiches",
   "a trifle",
   "boiled eggs",
   "a very large pie",
   "pickles",
   "toast",
   "plums"
  ],
  "lost": [
   "his hat",
   "his keys",
   "a bag of onions",
   "an umbrella",
   "one glove",
   "a tray of eggs"
  ]
 },
 "knots": {
  "opens": {
   "say": "When the last lift had gone, the Mirror opened. It holds nine days of light, so that's how long it takes to let it all out: the last nine days of the Earth with people on it, in order, just as they went.",
   "to": "wall"
  },
  "wall": {
   "say": "We'd been gone eleven years. We're four hours away, if you're light. So the whole town had been sitting in front of the big wall since breakfast, with blankets, and {food}, looking at nothing.",
   "to": "rain"
  },
  "rain": {
   "say": "Then there was a street. It was only a street, in the rain. And everybody made a noise that I'd never heard a town make. I don't think one of us had remembered to miss rain.",
   "to": "which"
  },
  "which": {
   "say": "After that it was people. Mostly from behind, mostly in a hurry. Everyone was standing on chairs and shouting out names. {kid}, who was born out here, said, “Which ones are ours?”",
   "choose": [
    {
     "say": "Look for our house",
     "to": "house"
    },
    {
     "say": "Look for {left}, who stayed",
     "to": "ladder"
    },
    {
     "say": "Go outside for a minute",
     "to": "outside"
    }
   ]
  },
  "house": {
   "say": "It came on the third day, for about a minute. It was smaller than I'd been saying. There was a light on upstairs. “You left the light on,” said {kid}.",
   "choose": [
    {
     "say": "“I must have done”",
     "then": "“For eleven years?” said {kid}. I said I'd been in a hurry. {kid} looked at it for the rest of the minute. “It's good, though,” said {kid}. “It looks as if you're just about to come back.”",
     "to": "ninth"
    },
    {
     "say": "“Somebody else is in”",
     "then": "There was a shape at the window, watering something. It was my plant. I'd felt bad about that plant for eleven years, and it was enormous.",
     "to": "ninth"
    }
   ]
  },
  "ladder": {
   "say": "{left} had a seat on the last lift, and never came. On the sixth day, there was {left}, right up against us, on a ladder, with a cloth, doing the glass. Then {left} stopped, and looked straight in.",
   "choose": [
    {
     "say": "Wave",
     "then": "We all did. Two thousand people, waving at a wall. I know how it works. It was days ago, and there was nobody there to wave at but the glass. But {left} had a think about it, and waved the cloth.",
     "to": "ninth"
    },
    {
     "say": "“You've missed a bit”",
     "then": "You shouldn't shout that at somebody who's four hours away. But {left} frowned, and leaned over, and did the top left corner again. I have never heard cheering like it.",
     "to": "ninth"
    }
   ]
  },
  "outside": {
   "say": "It was dark out, and very quiet. And it was going past. Nobody had told me that. It wasn't only coming to us. The street, and the rain, and all of them hurrying, went straight on by, to whoever's next.",
   "choose": [
    {
     "say": "Call the others out",
     "then": "They came out in their blankets. There's nothing to see, of course. You can't see light going by. Two thousand of us stood and looked at it until our feet got cold.",
     "to": "ninth"
    },
    {
     "say": "Wonder who's next",
     "then": "It's four years to the next star. I thought about them getting their chairs out. I hoped they'd like the rain. And I hoped somebody would tell them that we do have fronts.",
     "to": "ninth"
    }
   ]
  },
  "ninth": {
   "say": "On the ninth day it came to the end. It was a platform, and a short queue, and somebody with a list. There isn't any sound. But you could see the names being read out, twice, and then you could see it stop. Then the wall went grey.",
   "to": "after"
  },
  "after": {
   "say": "Nobody got up. “So it just goes on, does it?” said {old}, after a while. “Past us. To anyone who's behind. All of us, with the curtains open.” And then the whole town began to talk at once about what we ought to do.",
   "choose": [
    {
     "say": "Send something after it",
     "set": {
      "where": "answer"
     },
     "then": "It took a year to agree on the words. A whole year, for two thousand people, and in the end {kid} wrote it. It says: THAT WAS US. WE'RE ALL RIGHT. WHO ARE YOU?",
     "end": "That was us"
    },
    {
     "say": "Find a way to see it again",
     "set": {
      "where": "far"
     },
     "then": "You can't catch it up. Nothing can. But if there's a mirror out there, already in front of it, it'll come back by itself. So we wrote to everybody further out, to ask if they had happened to be holding one.",
     "end": "If they had happened to be holding one"
    },
    {
     "say": "Play it from the beginning",
     "set": {
      "where": "again"
     },
     "then": "We'd kept it, naturally. Somebody went to the back, and there was the street again, and the rain. It didn't say anything different. But this time we knew who to wait for, and nobody stood on the chairs.",
     "end": "Nobody stood on the chairs"
    },
    {
     "say": "Keep very quiet",
     "set": {
      "where": "quiet"
     },
     "then": "Some of us felt that we'd been rather loud. So we turned the lamps down, and sat still. It went on for an hour or so. Then {kid} said, very quietly, “How long are we doing this for?”",
     "end": "How long are we doing this for?"
    }
   ]
  },
  "a-chair": {
   "later": true,
   "when": {
    "where": [
     "answer"
    ]
   },
   "say": "It's four years to the next star, and four years back. So for the first eight years nobody worried. That's a while ago now. {old} still dusts the radio, and the chair in front of it, and the other chair.",
   "choose": [
    {
     "say": "Sit in the other chair",
     "then": "“That one's for them,” said {old}, quite kindly. So I sat on the floor. We listened to nothing at all until it was time for supper. It was a very good, clear line.",
     "end": "A very good, clear line"
    },
    {
     "say": "Ask what you'd say to them",
     "then": "“I'd let them go first,” said {old}. “They'll have had a long journey.” Then {old} got up, and moved the other chair a bit nearer to the fire.",
     "end": "Let them go first"
    }
   ]
  },
  "a-words": {
   "later": true,
   "when": {
    "where": [
     "answer"
    ]
   },
   "say": "{kid} has found out what we sent, all those years ago, and is horrified. “You asked who they were, and you never said who we were. You just said ‘us’.” There's going to be another meeting.",
   "choose": [
    {
     "say": "Send our names",
     "then": "All of them, one at a time, all day. When it got to me I went up to the front and said it, and there was a small gap before the next one. I think that is the most I've ever been anywhere.",
     "end": "A small gap before the next one"
    },
    {
     "say": "“They'll know”",
     "then": "“How will they?” said {kid}. I said that they'd seen us run for a bus in the rain, with a cake. {kid} thought about that. “All right,” said {kid}. “They'll know.”",
     "end": "In the rain, with a cake"
    }
   ]
  },
  "a-street": {
   "later": true,
   "when": {
    "where": [
     "answer",
     "far"
    ],
    "from": 3200
   },
   "say": "Something came in this morning. It isn't words. It's a picture, and it lasts for nine days exactly. There are things in it, going about, mostly from behind. I think it's a street. I think that it's raining, if that's what that is.",
   "choose": [
    {
     "say": "Get the chairs out",
     "then": "On the sixth day one of them stopped, and came right up close, and looked in. It hadn't got what you would call a face. But I knew the look. It thought that it had missed a bit.",
     "end": "It thought it had missed a bit"
    },
    {
     "say": "Shout out names",
     "then": "We didn't know any. But it seemed rude to sit there. So we stood on the chairs and shouted our own, and every so often, one of them turned round.",
     "end": "One of them turned round"
    }
   ]
  },
  "f-back": {
   "later": true,
   "when": {
    "where": [
     "far"
    ],
    "to": 2570
   },
   "say": "It rained on the wall this morning. Nobody had touched anything. It's the signal, come back. It must have met something, a very long way out, and turned round.",
   "choose": [
    {
     "say": "Fetch everybody",
     "then": "Half the people who had stood on the chairs couldn't manage a chair now. So {kid} and the others got up and did the shouting for them. “There's your mum!” they shouted. “There's your house!”",
     "end": "There's your house"
    },
    {
     "say": "Ask what it bounced off",
     "then": "Nobody could tell us. But {old} watched it all through, and said it wasn't quite the same. It was the least bit straighter. Whatever it was, it had held it up, and had a look, and got it level.",
     "end": "Got it level"
    }
   ]
  },
  "f-field": {
   "later": true,
   "when": {
    "where": [
     "far"
    ]
   },
   "say": "We keep a mirror up now, as big as a field, pointing back the way we came. It isn't for us. It's in case anyone behind us ever lets something go, and wishes that they hadn't.",
   "choose": [
    {
     "say": "Take your turn cleaning it",
     "then": "It takes a week, with a cloth. You start at the top left. By the time you've done the last corner the first one needs doing. I find that when I'm up there, I don't mind being looked at.",
     "end": "I don't mind being looked at"
    },
    {
     "say": "Stand in front of it",
     "then": "I only saw myself, very small, in the middle of a lot of dark. {kid} came and stood next to me. That was better. You could tell what it was a picture of.",
     "end": "What it was a picture of"
    }
   ]
  },
  "g-hat": {
   "later": true,
   "when": {
    "where": [
     "again"
    ]
   },
   "say": "We show it every year, all nine days. I know it by heart. On the fourth day a man comes round a corner and drops {lost}. This year {kid} said, “He's going to do it again.”",
   "choose": [
    {
     "say": "“He always does”",
     "then": "“Then somebody should tell him,” said {kid}. So when he came round the corner, the whole front row shouted, “Look out!” He dropped it. Then he looked round. He always looks round. We'd just never known why.",
     "end": "He always looks round"
    },
    {
     "say": "Shut your eyes for him",
     "then": "We all did it, the whole town, when he got to the corner. It only seemed fair. We've seen him do it every single year. But for all I know, this year he didn't.",
     "end": "For all I know"
    }
   ]
  },
  "g-worn": {
   "later": true,
   "when": {
    "where": [
     "again"
    ]
   },
   "say": "The fifth day has worn out. It's only the one street, and a dog. They've put up a notice, to ask if anybody would mind.",
   "choose": [
    {
     "say": "Say that you'd mind",
     "then": "I got there early, and there were four hundred people in front of me. None of us knew the dog. We'd each just thought that nobody else would come.",
     "end": "Nobody else would come"
    },
    {
     "say": "Do the fifth day yourselves",
     "then": "We act it out now. {old} is the street lamp. {kid} is most of the traffic. I'm the dog. I've got to come out of a gate, and look both ways, and go back in. People say that it's the best day.",
     "end": "I'm the dog"
    }
   ]
  },
  "q-hole": {
   "later": true,
   "when": {
    "where": [
     "quiet"
    ]
   },
   "say": "We've kept the curtains shut ever since. It isn't a rule. It's only that nobody likes to be the first. But {kid} has made a hole in ours, about as big as a pea.",
   "choose": [
    {
     "say": "Have a look",
     "then": "I had to kneel. It was just stars, thousands of them. They'd all left their curtains open. I don't know what I'd expected. I made the hole a bit bigger, so that we could both look.",
     "end": "They'd all left their curtains open"
    },
    {
     "say": "Sew it up",
     "then": "I did it in small, neat stitches. {kid} watched. “Now they'll know that somebody's in,” said {kid}. “You can see where they've been sewing.”",
     "end": "Somebody's in"
    }
   ]
  },
  "q-tune": {
   "later": true,
   "when": {
    "where": [
     "quiet"
    ]
   },
   "say": "There's a whistling on the radio. It's from a long way out, and it isn't meant for us. It isn't meant for anybody. It's how you whistle when you think that you're the only one in the building.",
   "choose": [
    {
     "say": "Join in",
     "set": {
      "where": "answer"
     },
     "then": "I know we don't. But I only did the low part. It stopped at once. We all held our breath. Then it went back, and began again from the beginning, a bit slower, so that I could keep up.",
     "end": "So that I could keep up"
    },
    {
     "say": "Leave them to it",
     "then": "You don't interrupt. But I turned the radio up, and I opened the door, and I noticed that all down the street, everybody else had opened theirs.",
     "end": "All down the street"
    }
   ]
  },
  "n-van": {
   "later": true,
   "say": "{kid} has worked out that if you could get in front of it, you could see it all again, from the first day. You'd have to go faster than light. We've got a van.",
   "choose": [
    {
     "say": "Explain the difficulty",
     "then": "I did it properly, with a pencil. {kid} was very patient. “So it's really only the speed that's wrong,” said {kid}. I looked at my pencil. I said yes, it was really only that.",
     "end": "Only the speed"
    },
    {
     "say": "Get in the van",
     "then": "We drove until supper. We didn't catch it. But when we stopped, all the dust we'd made came slowly along behind us, and went by, and we sat there with our {food} and watched where we'd been.",
     "end": "Where we'd been"
    }
   ]
  },
  "n-thumb": {
   "later": true,
   "say": "You can see the Mirror from here, if you know where to look. It's a small gold dot. You could cover it with your thumb. {old} says not to, because you never know when it might be looking for us.",
   "choose": [
    {
     "say": "Cover it, just for a second",
     "then": "I counted to three. When I took my thumb away, it was still there, exactly the same, as if it hadn't noticed. I said sorry anyway. I've been extra nice to it ever since.",
     "end": "I counted to three"
    },
    {
     "say": "Hold your thumb up beside it",
     "then": "I put my thumb next to it, not over it, so that it would know how big I was. {kid} did it as well. We must have looked as if we were telling it that everything was all right.",
     "end": "Everything was all right"
    }
   ]
  },
  "n-shoes": {
   "later": true,
   "say": "They've made it rain. It took nine years, and most of the pipes, and it's only in the one street. People have come from all over to stand in it, in completely the wrong shoes.",
   "choose": [
    {
     "say": "Stand in it",
     "then": "It's colder than it looks on the wall. Nobody had said. I suppose that nobody could have. It went right down the back of my neck, where I'd never have seen it.",
     "end": "Colder than it looks"
    },
    {
     "say": "Watch from a doorway",
     "then": "{old} said that's how it was done. You find a doorway, and you stand in it with someone you don't know. After a bit, the person next to me said, “It'll pass.” And I thought, oh, there it is. That's the bit we'd lost.",
     "end": "It'll pass"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "the-last-gap",
 "edition": 1,
 "title": "The last gap",
 "who": "The crew that closes it, and whoever comes after",
 "about": "The last piece of open ground on the Earth is at the bottom of the sea. It turns out to be exactly the size of a football pitch.",
 "year": 2412,
 "start": "bottom",
 "on": "Go on: {kid}, years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "mate": [
   "Dario",
   "Greta",
   "Osman",
   "Nell",
   "Jin",
   "Marta",
   "Leif",
   "Sefa",
   "Farid",
   "Ines",
   "Mateus",
   "Bea"
  ],
  "other": [
   "Yuki",
   "Anton",
   "Clara",
   "Kwame",
   "Priya",
   "Louis",
   "Ruth",
   "Marek",
   "Tove",
   "Sam",
   "Olga",
   "Bilal"
  ],
  "boss": [
   "Mrs Achebe",
   "Mr Lindqvist",
   "Mrs Haddad",
   "Mr Tanaka",
   "Mrs Novak",
   "Mr Doyle"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle"
  ],
  "ball": [
   "somebody's rolled-up jumper",
   "a cabbage",
   "nine socks in a tenth sock",
   "a bag of rags",
   "somebody's lunch, in tape",
   "a pillow, tied with string"
  ]
 },
 "knots": {
  "bottom": {
   "say": "The last piece of open ground on the Earth was at the bottom of the sea. Nobody had wanted it. It was four kilometres down, next to a trench, and they'd been leaving it till last for nearly four hundred years.",
   "to": "size"
  },
  "size": {
   "say": "It wasn't much. It was some mud, with a roof over it, and the loop going past on both sides. We'd pumped it dry. I paced it out. “A hundred metres by sixty,” I said. “That's a football pitch,” said {mate}.",
   "to": "crews"
  },
  "crews": {
   "say": "There were two crews. We'd been digging towards each other for nine years, and we'd met on the Tuesday. We had to close it by Friday. {boss} looked at the mud, and looked at all of us looking at the mud. “One match,” said {boss}.",
   "to": "match"
  },
  "match": {
   "say": "We had helmets for goalposts, and {ball} for a ball. I was the referee, because of my knee. It was nil–nil for two hours. Then {mate} gave it a great big kick, and it went inside the helmet, or else it went over it. Everybody looked at me.",
   "choose": [
    {
     "say": "“Goal!”",
     "then": "Half of them went mad. The other half stood with their hands on their hips. Then {other}, who had been in goal, and had seen it better than anyone, walked all the way up to {mate}. “Good kick,” said {other}, and didn't say another word about it.",
     "to": "close"
    },
    {
     "say": "“No goal”",
     "then": "It was my own side, and I'd said no. Nobody spoke to me. Then {mate} went and fetched the ball, and put it down in the middle, and came past me very close. “Thanks,” said {mate}, quietly. “I didn't want it to be over, either.”",
     "to": "close"
    },
    {
     "say": "“We'll have to ask the loop”",
     "to": "wait"
    }
   ]
  },
  "wait": {
   "say": "The loop had been going past the whole time, with a window in it. It had seen everything. But the light had set off, and it had to go all the way round the world, up and down every street of it, before it came back to us. Nine and a half hours. So we all sat down in the mud.",
   "choose": [
    {
     "say": "Sit with {mate}",
     "then": "“I know if it was in,” said {mate}, at about hour four. I waited. “I'm not going to tell you,” said {mate}. “It's nice, isn't it? Everybody down here thinking about the same thing.”",
     "to": "replay"
    },
    {
     "say": "Sit with the other side",
     "then": "I sat by {other}, who had been coming towards me for nine years. We worked it out. We'd both stopped for lunch at the same time, every day, a bit nearer each time, with a wall of rock between us. “I used to hear you laughing,” said {other}.",
     "to": "replay"
    }
   ]
  },
  "replay": {
   "say": "Then there it was, coming out of the far end: all our own backs, running about. Forty-four of us squashed up to one window. And just as {mate} went to kick it, somebody stepped in front and blocked the whole view. It was the referee.",
   "to": "close"
  },
  "close": {
   "say": "So then it was time. The machines do a million kilometres a day. We were going to do the last two hundred metres by hand. It was only mud. There were bootmarks all over it, and four helmets. “If anyone's got anything to say,” said {boss}, “say it now.”",
   "choose": [
    {
     "say": "Say nothing, and close it",
     "set": {
      "where": "up"
     },
     "then": "We all put a hand on the spanner. On the radio you could hear them cheering, everywhere, all at once. It went on for ages. Then it went a bit quiet, everywhere, all at once, while everybody looked round for somewhere to stand.",
     "end": "Somewhere to stand"
    },
    {
     "say": "Put the ball on the spot",
     "set": {
      "where": "under"
     },
     "then": "I put it in the middle, where you start. They built over it very carefully. So the last thing on the last piece of ground is a kick-off, all ready, and nobody's taken it yet.",
     "end": "Nobody's taken it yet"
    },
    {
     "say": "Ask for a bit longer",
     "set": {
      "where": "late"
     },
     "then": "“How long?” said {boss}. I said, about a half. {boss} looked at the time, and at four hundred years of work, and picked up the radio. “There'll be a slight delay,” said {boss}. “Technical.” And we all swapped ends.",
     "end": "We all swapped ends"
    },
    {
     "say": "“Couldn't it go round?”",
     "set": {
      "where": "pitch"
     },
     "then": "A tube can bend. {mate} showed me, with a bit of string. It would make the loop two hundred metres shorter than it ought to be, out of ten billion kilometres. {boss} looked at the ceiling for a while. “I never saw any string,” said {boss}.",
     "end": "I never saw any string"
    }
   ]
  },
  "u-step": {
   "later": true,
   "when": {
    "where": [
     "up"
    ]
   },
   "say": "There isn't any ground now, so people have to stand on things. We've got a step. {kid} and I sit out on it in the evenings. People go by, and slow down, and you can see them thinking what a good step it is.",
   "choose": [
    {
     "say": "Budge up",
     "then": "“Is there room?” they said, and there was, and then there was again. By ten o'clock there were fourteen of us on it. The last one had brought a smaller step.",
     "end": "A smaller step"
    },
    {
     "say": "Let {kid} have it",
     "then": "I said I'd stand. {kid} sat right in the middle, being in charge of it, for about a minute. Then {kid} shuffled over, and patted the bit that was left.",
     "end": "The bit that was left"
    }
   ]
  },
  "u-jar": {
   "later": true,
   "when": {
    "where": [
     "up",
     "late"
    ]
   },
   "say": "We've got a jar of mud from the last gap. It says MUD on the label, in case anyone should wonder. It came to {old}, and then to me. {kid} would like to put a bean in it.",
   "choose": [
    {
     "say": "Put a bean in it",
     "then": "It came up in a week. It's got as far as the ceiling now, and it's having a look along the top of the cupboard. I don't think it knows that it's the only one. Nobody's liked to say.",
     "end": "Nobody's liked to say"
    },
    {
     "say": "Keep the lid on",
     "then": "We take it off once a year, at New Year, and everybody has one sniff. Nobody speaks. Then somebody always says, “Rain,” and somebody else always says, “No. Saturday.”",
     "end": "No, Saturday"
    }
   ]
  },
  "u-spade": {
   "later": true,
   "when": {
    "where": [
     "up",
     "under"
    ]
   },
   "say": "We were always diggers, in our family. There's nothing left to dig. But {old} still goes out with a spade every morning, at seven, and comes home at four.",
   "choose": [
    {
     "say": "Follow {old}",
     "then": "{old} went as far as a quiet corner, and leaned on the spade, and watched everybody else going to work. At four o'clock {old} knocked some mud off it that wasn't there. I got home first, and put the kettle on, and asked if it had been a long day.",
     "end": "A long day"
    },
    {
     "say": "Ask how it's going",
     "then": "“Slow,” said {old}. “But they're coming along nicely on the other side.” I don't know who's on the other side. I've started putting in two sandwiches.",
     "end": "Two sandwiches"
    }
   ]
  },
  "x-turn": {
   "later": true,
   "when": {
    "where": [
     "under"
    ]
   },
   "say": "Everybody in our family knows about the ball. It's on the spot, at the very bottom of everything, ready for the kick-off. Tonight, when I'd turned the lamp out, {kid} said, “Whose turn is it?”",
   "choose": [
    {
     "say": "“Ours”",
     "then": "“Then why don't we take it?” said {kid}. I said that the referee had stopped to tie a bootlace. “All this time?” said {kid}. I said it was a very long lace.",
     "end": "A very long lace"
    },
    {
     "say": "“Theirs”",
     "then": "{kid} lay there for a while, in the dark. Then I heard {kid} get out of bed, and go and stand by the door. “What are you doing?” I said. “Marking,” said {kid}.",
     "end": "Marking"
    }
   ]
  },
  "x-found": {
   "later": true,
   "when": {
    "where": [
     "under"
    ],
    "mirror": true
   },
   "say": "The Mirror has been in touch. It's found a small round thing underneath itself, right at the bottom, that isn't in the plans. It wants to know whose it is, and what it's supposed to do.",
   "choose": [
    {
     "say": "“Go round it, please”",
     "then": "It went round it. Then it asked me if there was anything else it ought to be going round. I said that I'd have to think. That was in March. I'm on the ninth page.",
     "end": "The ninth page"
    },
    {
     "say": "“You're supposed to kick it”",
     "then": "There was a long wait. Then the floor went up by about an inch, everywhere, all round the world, and came down again. Every cup rattled. “Like that?” it said.",
     "end": "Like that?"
    }
   ]
  },
  "y-whistle": {
   "later": true,
   "when": {
    "where": [
     "late"
    ]
   },
   "say": "They closed the gap in the end. But nobody ever blew the whistle. So the match is still on, officially. Every year both sides turn out, on whatever there is to stand on. The whistle's come down to me.",
   "choose": [
    {
     "say": "Blow it",
     "then": "I put it to my mouth, and everybody stopped, and looked at me. It was how you'd look at someone standing by a balloon with a pin. I gave it a wipe, and put it back in my pocket. “Just cleaning it,” I said.",
     "end": "Just cleaning it"
    },
    {
     "say": "Play on",
     "then": "It's four thousand and six all, or somewhere near there. {kid} went on at left back, and shook hands with somebody whose great-great-grandmother was sent off. They said that she'd have wanted to say sorry. Then they said, no, she wouldn't.",
     "end": "Somewhere near there"
    }
   ]
  },
  "y-late": {
   "later": true,
   "when": {
    "where": [
     "late"
    ]
   },
   "say": "We're always late, in our family. One of us once held up the whole planet for forty-five minutes, and nobody has liked to let the side down since.",
   "choose": [
    {
     "say": "Be on time, for once",
     "then": "I got there at nine, exactly. There was nobody in. They'd all allowed for me. So I had forty-five minutes in an empty room, with the light coming in, and nothing to do. I think I see now what it was about.",
     "end": "They'd all allowed for me"
    },
    {
     "say": "Keep them waiting",
     "then": "“Technical,” I said, when I came in. They all moved up without looking round. Somebody had put a plate over my dinner. You can't buy that.",
     "end": "A plate over my dinner"
    }
   ]
  },
  "z-grass": {
   "later": true,
   "when": {
    "where": [
     "pitch"
    ]
   },
   "say": "I look after the pitch. You go down through a hatch, and you're not to tell anybody, and everybody who's been told not to tell anybody comes on Sundays. There's grass on it now. It took sixty years, and a great many lamps.",
   "choose": [
    {
     "say": "Bring {kid}",
     "then": "{kid} stopped at the edge, in socks, and wouldn't step on to it. “Is it wet paint?” said {kid}. I said no, it was just that colour. I went first. Then I turned round to look, and {kid} was lying on it, face down, with both arms out.",
     "end": "It's just that colour"
    },
    {
     "say": "Lock up",
     "then": "I counted twenty-two out, and there was still a light on. It was the Mirror, looking in over the wall. It's been going round us for all these years, and I suppose that it had started to wonder why. So I left it the ball.",
     "end": "I left it the ball"
    }
   ]
  },
  "z-short": {
   "later": true,
   "when": {
    "where": [
     "pitch"
    ]
   },
   "say": "They've added up the whole loop, and it's two hundred metres short. A person has come down here with a clipboard. They're standing on the halfway line, and they haven't written anything yet.",
   "choose": [
    {
     "say": "Tell the truth",
     "then": "I told them all of it, with the string. They thought for a good while. Then they wrote something down, and turned the clipboard round to show me. It said: ROUNDING. They asked if we had any boots in a nine.",
     "end": "Rounding"
    },
    {
     "say": "“It's always been here”",
     "then": "“Has it?” they said. “Always,” I said. They went and looked it up, and came back, and by then it had. It's on the map now. It's a very small green mark, and next to it, it says ALWAYS.",
     "end": "Always"
    }
   ]
  },
  "n-goal": {
   "later": true,
   "when": {
    "mirror": true
   },
   "say": "At our house, on big days, people sit on two sides of the room. It's about whether it was in. It's been going on for longer than anyone can remember. This year {kid} stood up in the middle and said, “Well, was it?”",
   "choose": [
    {
     "say": "“It was in”",
     "then": "Half the room cheered. {kid} nodded, and thanked me, and went and sat down with the other half. I asked why, afterwards. “They looked as if they needed one more,” said {kid}.",
     "end": "They needed one more"
    },
    {
     "say": "“You'd have to have been there”",
     "then": "“It's only light,” said {kid}. “It's still going round in there. So it's still happening, isn't it? It's just not here.” The whole room went quiet. We could all see it: the mud, and the helmets, and somebody just about to kick.",
     "end": "Somebody just about to kick"
    }
   ]
  },
  "n-card": {
   "later": true,
   "when": {
    "mirror": true
   },
   "say": "On the day they closed the last gap, the light took nine and a half hours to go round. You could wave at breakfast, and see it at tea. Now the loop holds {light}. {kid} and I went up to the window, to see what was coming by.",
   "choose": [
    {
     "say": "Look",
     "then": "It was a person, holding up a card. They must have stood there for ages. It said: IS ANYBODY GETTING THIS? I nodded. It was all that I could think of. {kid} did it too. We nodded for quite some time.",
     "end": "We nodded for quite some time"
    },
    {
     "say": "Hold up a card of your own",
     "then": "I'd had weeks to think, and I still didn't know what to put. In the end {kid} took the pen. It says: IT'S YOUR TURN TO WASH UP. “It'll be true for somebody,” said {kid}.",
     "end": "It'll be true for somebody"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "everyones-loop",
 "edition": 1,
 "title": "Everyone's loop",
 "who": "The mayor of a small town, and whoever comes after",
 "about": "Every town with a loop of its own is asked to join it to the big one. There's just one thing about joining, and it's on the page that got turned over.",
 "year": 2350,
 "start": "bins",
 "on": "Go on: {kid}, years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle"
  ],
  "town": [
   "Nether Wick",
   "Long Ottery Moor",
   "Pudding Cross",
   "Great Dunning",
   "Owl Fell",
   "Tarry Bridge",
   "Marrow Green",
   "Candle Moor",
   "Little Ambling",
   "Saltby Hill"
  ],
  "next": [
   "Upper Quill",
   "Stoke Parva",
   "Gosling Magna",
   "Hobb's End Green",
   "Thrupp St Mary",
   "Far Pickering",
   "Winklow",
   "East Mumble",
   "Crabbe Hatch",
   "Lower Sopping"
  ],
  "guest": [
   "Mr Okonjo",
   "Mrs Lindgren",
   "Miss Pereira",
   "Mr Yamada",
   "Mrs Farouk",
   "Mr Dufour",
   "Miss Kowalska",
   "Mr Ibarra"
  ]
 },
 "knots": {
  "bins": {
   "say": "I'm the mayor of {town}. It's mostly bins. But we've got a loop of our own, that our great-grandparents dug, and if you stand in the right place you can see the back of your own head, one second ago.",
   "to": "letter"
  },
  "letter": {
   "say": "A second isn't a lot. But if you turn round quickly, you can very nearly catch yourself. We have all our weddings in front of it. Then the letter came. Everyone's Loop had got as far as our valley, and it wondered if it could have ours.",
   "to": "guest"
  },
  "guest": {
   "say": "They sent {guest}, who was very nice about it. “You'd have an hour, instead of a second,” said {guest}. We all thought about an hour. “There's just one thing,” said {guest}, and turned over two pages at once.",
   "to": "thing"
  },
  "thing": {
   "say": "“Go back a page,” said {old}. So {guest} did. “When you join two loops, the light swaps over,” said {guest}. “You'd be looking at {next}. And {next} would be looking at you.” Nobody spoke. We haven't spoken to {next} since the business with the goose.",
   "to": "shut"
  },
  "shut": {
   "say": "“For ever?” I said. “Only till one of you shuts your window,” said {guest}. “Then the other one gets the hour. People usually sort it out between them.” I could see that {guest} had never been to {next}. Then everybody in the hall looked at me.",
   "choose": [
    {
     "say": "Say no",
     "to": "no"
    },
    {
     "say": "Say yes",
     "to": "yes"
    },
    {
     "say": "Go and see the mayor of {next}",
     "to": "walk"
    }
   ]
  },
  "no": {
   "say": "I said no. It came out louder than I'd meant. “That's quite all right,” said {guest}, and wrote it down. The next week the Mirror got to the edge of the town, under the grass, and stopped, and had a think. Then it went round us.",
   "to": "round"
  },
  "round": {
   "say": "So there it was, on every side, an hour long, with everybody in the world in it. And there we were in the middle, with our second. {kid} lay down in the road with one ear on the ground. “It's humming,” said {kid}.",
   "choose": [
    {
     "say": "Hold out",
     "set": {
      "where": "own"
     },
     "then": "It isn't much, a second. But it's ours, all the way round. At the next wedding I stood at the back. They both turned round, as fast as they could, and I'll swear that this time one of them got a sleeve.",
     "end": "One of them got a sleeve"
    },
    {
     "say": "Dig a small hole, just to look",
     "set": {
      "where": "hole"
     },
     "then": "It's only a little one, about as high as {kid}. You can see in, and they can see out. Yesterday a man went by with a ladder, and took his hat off to us. We've voted on whether that counts as joining. It came out level.",
     "end": "Whether that counts as joining"
    }
   ]
  },
  "yes": {
   "say": "I said yes. They did it on the Thursday. They bring the new piece in next to the old one, and slide it across, and there isn't even a flicker. We all stood in our places, in our good coats, to see ourselves an hour ago.",
   "to": "swap"
  },
  "swap": {
   "say": "And it was {next}. All of them, in a row, from behind, in their good coats. I'd never seen them from that side. They'd had their hair cut specially. It came to me that they'd be looking at ours.",
   "choose": [
    {
     "say": "Shut our window, so that they can have it",
     "set": {
      "where": "joined"
     },
     "then": "You can do it with one hand. We couldn't hear a thing, of course. But the next morning there was a goose on the town hall steps, in a basket, with a label round its neck. It said: SORRY ABOUT THE OTHER ONE.",
     "end": "Sorry about the other one"
    },
    {
     "say": "Leave it just as it is",
     "set": {
      "where": "joined"
     },
     "then": "Nobody's shut anything. We keep an eye on their backs, and they keep an eye on ours. If somebody's label is sticking out, we ring up. It's the best arrangement we've ever had with them, and neither of us would ever have agreed to it.",
     "end": "If somebody's label is sticking out"
    }
   ]
  },
  "walk": {
   "say": "It's only a mile and a half. I hadn't been since the goose. The mayor of {next} was just coming out of the gate, with a coat on, to walk over and see me. “What are you going to say?” said the mayor of {next}. “What are you?” I said.",
   "choose": [
    {
     "say": "“We could just join each other”",
     "set": {
      "where": "own"
     },
     "then": "So we did. Ours was a second, and theirs was a second, and now it's two. We take turns with the window. Everyone's Loop wrote to say well done, and had we thought any further? We're thinking. You can do a lot more of it in two seconds.",
     "end": "Two seconds"
    },
    {
     "say": "“We could both say yes, if”",
     "set": {
      "where": "joined"
     },
     "then": "We wrote the “if” on the back of the letter. If, once a year, everybody in the whole loop would shut their window for an hour, except for one person. We didn't think they'd have it. They said that nobody had ever asked. {kid} went first.",
     "end": "Except for one person"
    }
   ]
  },
  "j-turn": {
   "later": true,
   "when": {
    "where": [
     "joined"
    ],
    "to": 2500
   },
   "say": "There's one loop, and there's everybody in the world, so there's a list. You get your hour once, if you get it at all. {old}'s came up today. We all put our coats on and went along.",
   "choose": [
    {
     "say": "Stay with {old}",
     "then": "{old} looked for about a minute. “That'll do,” said {old}. “I know what I look like.” And {old} gave the rest of it to the next person, who had a look, and gave the rest to the next. They were still at it when we went home.",
     "end": "I know what I look like"
    },
    {
     "say": "Wait outside",
     "then": "It was a long hour. I'd thought that there might be tears. Then the door opened. “I've had my coat on inside out since breakfast,” said {old}. “And not one of you said.”",
     "end": "Not one of you said"
    }
   ]
  },
  "j-parting": {
   "later": true,
   "when": {
    "where": [
     "joined"
    ]
   },
   "say": "I've had the same person in my window every morning for years. I don't know who it is. I've only ever seen the back. It's got a very neat parting, and it's always there by eight.",
   "choose": [
    {
     "say": "Try to find out",
     "then": "The trouble is, they can't see me. They've got somebody else. So I pinned a note between my own shoulders, for whoever has got me. It says: WHO'S YOURS?",
     "end": "Who's yours?"
    },
    {
     "say": "Leave it at that",
     "then": "One week they weren't there. I didn't get a thing done. They were back on the Tuesday, with a stick, a bit after eight. I went straight out and bought a cake. I had to eat it myself. But I knew who it was for.",
     "end": "I knew who it was for"
    }
   ]
  },
  "j-goose": {
   "later": true,
   "when": {
    "where": [
     "joined"
    ]
   },
   "say": "There's a goose in the loop. It goes by at about ten past four, from behind, in a hurry. It's been doing it for as long as anyone can remember, and nobody knows whose it is.",
   "choose": [
    {
     "say": "Follow it back",
     "then": "I went from town to town. “It isn't ours,” they all said. “We thought it was yours.” At the very last house, they opened the door just a little way, and said that they'd never seen a goose. I could hear it in the kitchen.",
     "end": "I could hear it in the kitchen"
    },
    {
     "say": "Set your watch by it",
     "then": "The whole town does. Lessons finish at goose. If you're meeting somebody, it's half an hour before goose, or just after. Once, it was late. We all stood in the street, not looking at each other, until it came.",
     "end": "Just after goose"
    }
   ]
  },
  "o-catch": {
   "later": true,
   "when": {
    "where": [
     "own"
    ]
   },
   "say": "We're in the guidebook now, as the last town that has a loop of its own. They come from all over the world to see themselves a moment ago. And they all do the same thing. They all turn round, very fast.",
   "choose": [
    {
     "say": "Tell them that they can't catch it",
     "then": "“I know,” said the woman, and did it again. I've lived here all my life. When they'd all gone home, and I'd locked up, I had one more go.",
     "end": "One more go"
    },
    {
     "say": "Sell them something",
     "then": "We do a little mirror on a stick. It shows you exactly the same, only quicker. I explain that to every single person who buys one. “Yes,” they say, “but this one's from here.”",
     "end": "This one's from here"
    }
   ]
  },
  "o-post": {
   "later": true,
   "when": {
    "where": [
     "own"
    ]
   },
   "say": "The letter still comes. Every year, on the same day, Everyone's Loop asks if we'd care to join. {old} always answers it. This year {old} has a bad wrist, and has given me the pen, and the box with all the others in.",
   "choose": [
    {
     "say": "Read the others first",
     "then": "The first one starts, “Dear Sir or Madam.” By the tenth it's mostly about the garden. Then, at the very bottom, every single year: “P.S. Would you like to join?” And ours: “P.S. No, thank you. Love to Joan.”",
     "end": "Love to Joan"
    },
    {
     "say": "Just answer it",
     "then": "I put, “No, thank you.” It looked a bit bare. So I put in about {kid}'s tooth. By Friday we'd had a card back, to say well done about the tooth. It was signed by four million people.",
     "end": "About the tooth"
    }
   ]
  },
  "o-key": {
   "later": true,
   "when": {
    "where": [
     "own",
     "hole"
    ]
   },
   "say": "{kid} is the mayor now, and thinks that it's time we joined. I'm only the one who used to say no. But I've still got the key.",
   "choose": [
    {
     "say": "Hand it over",
     "set": {
      "where": "joined"
     },
     "then": "It was so stiff that it took both of us. I'd always wondered what was on the other side of that gate. It was another gate. It opened at the same moment, and there was somebody standing there with a key, looking just as surprised.",
     "end": "Another gate"
    },
    {
     "say": "Say that you've lost it",
     "then": "I said I'd had it a minute ago. {kid} helped me look for it all evening, under everything. It was in my hand the whole time. “Never mind,” said {kid}, looking straight at it. “We'll have another look tomorrow.”",
     "end": "We'll have another look tomorrow"
    }
   ]
  },
  "h-bigger": {
   "later": true,
   "when": {
    "where": [
     "hole"
    ]
   },
   "say": "The hole's got bigger. Nobody has done it. I think it's just from being looked through. You could get a chair through it now.",
   "choose": [
    {
     "say": "Put a chair in it",
     "then": "It has two legs in our town, and two legs in the rest of the world. {old} sits there most afternoons. People like to stop and ask {old} what it's like on the other side. “Which one?” says {old}.",
     "end": "Which one?"
    },
    {
     "say": "Put a door on it",
     "set": {
      "where": "joined"
     },
     "then": "We only did it so that it could be shut. But then it had to have a bell, in case. And then somebody had to be in, because of the bell. And it seemed silly not to have the kettle on. I suppose that's how it happens.",
     "end": "I suppose that's how it happens"
    }
   ]
  },
  "h-hat": {
   "later": true,
   "when": {
    "where": [
     "hole"
    ]
   },
   "say": "A person comes past the hole with a ladder, every day at five, and always takes their hat off to us. Their mother did it before them. We've never known what to do about it.",
   "choose": [
    {
     "say": "Do it back",
     "then": "I haven't got a hat. So I went and bought one, and wore it all day, so that I could take it off at five. It's a good hat. I've started to look forward to things.",
     "end": "So that I could take it off"
    },
    {
     "say": "Ask them in",
     "then": "They came in ladder first, and it took most of the afternoon. They had a look round. It doesn't take long. “It's very small,” they said. I said it was. They put the ladder down. “Could I have a go at the second?”",
     "end": "Could I have a go at the second?"
    }
   ]
  },
  "n-jam": {
   "later": true,
   "say": "{kid} wanted to know why you can't see your own back. I said that you can. It just takes a bit of arranging.",
   "choose": [
    {
     "say": "Get two mirrors",
     "then": "We did it in the bathroom, with one in front and one behind. {kid} looked for a long time, first with one eye, and then with the other. “Is that all it is?” said {kid}. “The whole planet?” I said yes. More or less.",
     "end": "More or less"
    },
    {
     "say": "“That's what other people are for”",
     "then": "{kid} thought it over, and then turned round, and stood very straight. “Go on, then,” said {kid}. “What's it like?” I said that it was a good one. I said there was some jam on it. “Still?” said {kid}.",
     "end": "Still?"
    }
   ]
  },
  "n-mayor": {
   "later": true,
   "say": "They've asked me to be mayor. “It's mostly bins,” they said. There's a picture of every mayor there's ever been, all along the hall, and every one of them looks as if they've just been asked a question.",
   "choose": [
    {
     "say": "Say yes",
     "then": "Mine's up now. I tried to look like somebody who knew the answer. {kid} says that I look like somebody who's left the gas on.",
     "end": "Somebody who's left the gas on"
    },
    {
     "say": "Say you'll think about it",
     "then": "I went and sat in the hall, after it was shut, with all of them round me. I asked them how they'd known what to do. It was very quiet. And I noticed that every one of them was looking at the one next to them.",
     "end": "The one next to them"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "who-may-look",
 "edition": 1,
 "page": "walk",
 "empty": true,
 "title": "Who may look",
 "who": "Two sisters, and everyone who asks after them",
 "about": "The cameras are opened to everyone. One sister wants to look. The other wants them switched off.",
 "year": 2140,
 "start": "open",
 "on": "Go on: the same room, years later",
 "slots": {
  "sis": [
   "Ines",
   "Ruth",
   "Marta",
   "Nell",
   "Yuki",
   "Greta",
   "Priya",
   "Bea",
   "Hana",
   "Clara",
   "Alba",
   "Zadie",
   "Mei",
   "Sunniva",
   "Noor",
   "Lien",
   "Juno",
   "Isolde",
   "Anouk",
   "Ada"
  ],
  "item": [
   "The big gloves",
   "Odd socks",
   "A pencil behind one ear",
   "Yesterday's jumper",
   "Her lunch in her coat pocket",
   "One earring",
   "My school scarf",
   "A plaster on her thumb"
  ],
  "day": [
   "Monday",
   "Tuesday",
   "Wednesday",
   "Thursday",
   "Friday"
  ],
  "late": [
   "ten minutes late",
   "half an hour late",
   "in time for tea",
   "late, and not to wait",
   "late, and to take the washing in",
   "late, and there was soup"
  ],
  "name": [
   "Mr Okafor",
   "Mrs Lindqvist",
   "Mr Bell",
   "Mrs Tanaka",
   "Mr Farkas",
   "Mrs Achebe",
   "Mr Doyle",
   "Mrs Novak",
   "Mr Haddad",
   "Mrs Silva"
  ]
 },
 "knots": {
  "open": {
   "stage": {
    "at": [
     2.2,
     -7
    ],
    "look": 0
   },
   "say": "They've opened the cameras. Any room that has them, any moment since the day they went on, for anyone who asks. You put your name in a book and you wait your turn. Nobody asks you why.",
   "to": "sister"
  },
  "sister": {
   "stage": {
    "at": [
     8.6,
     5.6
    ],
    "look": -1.6,
    "up": 0.12
   },
   "say": "My sister {sis} came too, to try and stop me. She thinks they should all go off, for good. There's a vote tonight. We have the same nose and we have never once voted the same way.",
   "to": "room"
  },
  "room": {
   "stage": {
    "at": [
     7.3,
     10.4
    ],
    "look": 1.41
   },
   "say": "This is where our mother worked. She never said much about it. “It's a room,” she used to say. I put the goggles on, and asked for a {day} morning, nineteen years ago.",
   "to": "there"
  },
  "there": {
   "stage": {
    "at": [
     7.3,
     10.4
    ],
    "look": 1.41,
    "moment": -22,
    "called": "Nineteen years ago"
   },
   "say": "And there she is. {item}. She has written the door number on the board, because she never could remember it, and now she's wiping it off so nobody will know. Her shoulders are going. She's humming.",
   "to": "enough"
  },
  "enough": {
   "say": "“That's enough now,” said {sis}, who hadn't looked. “She didn't know we'd be here.”",
   "choose": [
    {
     "say": "Take the goggles off",
     "to": "off"
    },
    {
     "say": "Follow her",
     "to": "follow"
    },
    {
     "say": "Give {sis} the goggles",
     "to": "give"
    }
   ]
  },
  "off": {
   "stage": {
    "at": [
     7.3,
     10.4
    ],
    "look": 1.41
   },
   "say": "It went back to being a room. {sis} took my arm. “You could just ask me,” she said. “I was there as well.”",
   "choose": [
    {
     "say": "Ask what she was humming",
     "then": "{sis} thought for a bit, and then she did it, all of it, with the wrong note in the middle. I had forgotten the wrong note. No camera in the world had that.",
     "to": "vote"
    },
    {
     "say": "Say it isn't the same",
     "then": "“No,” said {sis}. “Mine changes. Every time I think of her she's a bit different, and so am I. That one in there will be wiping that board for ever.”",
     "to": "vote"
    }
   ]
  },
  "follow": {
   "stage": {
    "at": [
     8.6,
     15.7
    ],
    "look": -0.53,
    "door": 1,
    "moment": -8,
    "called": "Nineteen years ago"
   },
   "say": "The door is locked these days, but I had seen the number before she wiped it. So we went through, she and I, nineteen years apart. She picked up the phone. I know this call. She's ringing home.",
   "to": "ringing"
  },
  "ringing": {
   "say": "She's ringing to say she'll be {late}. And nobody is going to answer, because {sis} and I are in the garden. We can hear it. We're in the middle of a game.",
   "choose": [
    {
     "say": "Stay until she gives up",
     "then": "She let it ring for a long time. And I could see her face, which I never could from the garden. She was smiling. She knew exactly where we were.",
     "to": "vote"
    },
    {
     "say": "Tell {sis}",
     "then": "“I remember that,” said {sis}. “I've felt bad about that for nineteen years.” So I told her what our mother's face was doing. {sis} didn't say anything. Then she held out her hand for the goggles.",
     "to": "vote"
    }
   ]
  },
  "give": {
   "stage": {
    "at": [
     7.3,
     10.4
    ],
    "look": 1.41
   },
   "say": "{sis} held them for a while as if they were hot. Then she put them on. I couldn't see what she saw. I could only see her, standing in an empty room, moving her head a little to follow somebody.",
   "choose": [
    {
     "say": "Ask what she can see",
     "then": "“She's gone through the door,” said {sis}. “She'll be back in a minute.” We waited. I think it was the nicest I have ever felt towards my sister.",
     "to": "vote"
    },
    {
     "say": "Say nothing",
     "then": "When she took them off she folded them up very carefully. “Well,” she said. “I still think it's wrong.” She had hold of my sleeve, and she didn't let go till we were outside.",
     "to": "vote"
    }
   ]
  },
  "vote": {
   "stage": {
    "at": [
     8.6,
     5.6
    ],
    "look": -1.6,
    "up": 0.12
   },
   "say": "Then it was time to vote. It isn't really about our mother. It's about everybody's, and everybody. You can hear the light going round in here, or you think you can. {sis} said, “Go on, then. You first.”",
   "choose": [
    {
     "say": "Leave them open to everyone",
     "set": {
      "where": "open"
     },
     "then": "They stayed open. The week after, I came back, and there was {sis}'s name in the book, just above where mine was going to go. I turned the page and wrote mine on the next one, so that she wouldn't know.",
     "end": "The next page"
    },
    {
     "say": "Turn them all off",
     "set": {
      "where": "off"
     },
     "then": "They went off at midnight. {sis} said, “There. Now she's ours again.” I think so too. But I tried to tell somebody about her today, and I couldn't remember which hand she wrote with.",
     "end": "Which hand"
    },
    {
     "say": "You have to ask first",
     "set": {
      "where": "ask"
     },
     "then": "Now you have to ask whoever it is, and if you can't ask them, you ask their family. So once a year I fill in a form, and send it to my sister, and she makes me say please.",
     "end": "Once a year, please"
    },
    {
     "say": "You can only look at yourself",
     "set": {
      "where": "self"
     },
     "then": "So I looked for the day she brought me to work. I'm six, and very bored, and there's a hand holding mine. That's all they let you see. I've never looked so hard at a hand.",
     "end": "Only the hand"
    }
   ]
  },
  "o-book": {
   "later": true,
   "when": {
    "where": [
     "open"
    ]
   },
   "stage": {
    "at": [
     7,
     1.3
    ],
    "look": 0.2
   },
   "say": "I look after the book now. People put down who they've come to see and what for. You would think it would be birthdays. {name} comes every {day}, and always writes the same thing: nothing much.",
   "choose": [
    {
     "say": "Ask what it is",
     "then": "“She's looking for her keys,” said {name}. “It takes her eleven minutes. They're in her hand.” And then, at the door: “I never help. I just like to be there.”",
     "end": "In her hand"
    },
    {
     "say": "Don't ask",
     "then": "I didn't ask. But one {day} the chair was empty, and at closing time I put the name in the book myself, and wrote: nothing much. And I went and sat there for a bit.",
     "end": "Nothing much"
    }
   ]
  },
  "o-form": {
   "later": true,
   "when": {
    "where": [
     "open"
    ]
   },
   "stage": {
    "at": [
     7.3,
     10.4
    ],
    "look": 1.41
   },
   "say": "A man wants to see what his neighbour was doing on a {day} in March. He's allowed. Anybody is. He has a notebook with him, and he's sharpened the pencil.",
   "choose": [
    {
     "say": "Show him",
     "then": "The neighbour was standing at the window with a notebook, looking at him. He watched it twice. Then he asked if I had a rubber.",
     "end": "Two notebooks"
    },
    {
     "say": "Tell him it's broken",
     "then": "I told him it was broken. He said it had been working for the lady before. I said yes, and that it only worked for her because she was smiling when she asked. He came back on the Friday, and tried.",
     "end": "He tried"
    }
   ]
  },
  "f-box": {
   "later": true,
   "when": {
    "where": [
     "off"
    ]
   },
   "stage": {
    "at": [
     12.3,
     6.3
    ],
    "look": 0,
    "up": 0,
    "laps": 110
   },
   "say": "The cameras have been off for years. But nobody thought to vote about the Box. It's only mirrors. So people come here, very quietly, and stand, and get fifteen seconds of themselves from behind.",
   "choose": [
    {
     "say": "Stay for your fifteen seconds",
     "then": "There I was, going grey at the back. Nobody had told me. I stood up a bit straighter, and fifteen seconds later, so did I.",
     "end": "So did I"
    },
    {
     "say": "Bring somebody with you",
     "then": "I brought {sis}, and we stood side by side. She said, “If we leave now, we'll still be in there for a bit, with nobody looking.” So we ran.",
     "end": "With nobody looking"
    }
   ]
  },
  "f-one": {
   "later": true,
   "when": {
    "where": [
     "off"
    ]
   },
   "stage": {
    "at": [
     8.6,
     5.6
    ],
    "look": 0.6,
    "up": 0.3
   },
   "say": "I came to clean, and I found one still on. It's up in the corner with a small red light. It must have been going the whole time, all these years, looking at an empty room. Nobody knows but me.",
   "choose": [
    {
     "say": "Turn it off",
     "then": "I got the steps out. Before I did it, I said thank you. It had only been doing what it was asked. Then I had my sandwiches there, and it was very private, and I didn't like it.",
     "end": "Very private"
    },
    {
     "say": "Leave it on",
     "stage": {
      "wave": 1
     },
     "then": "I dusted it. Every morning I say hello to it, and every night I say goodnight. If they ever look, they will think that this was a very friendly room.",
     "end": "A very friendly room"
    }
   ]
  },
  "a-stairs": {
   "later": true,
   "when": {
    "where": [
     "ask"
    ]
   },
   "stage": {
    "at": [
     7.3,
     10.4
    ],
    "look": 1.41
   },
   "say": "I've had a letter. Somebody called {name} would like to look at me, on a {day}, forty years ago. You have to give a reason, and there's a box for it. In the box it says: you were kind to me on some stairs.",
   "choose": [
    {
     "say": "Say yes",
     "then": "I said yes. And I asked if I could come too, because I don't remember it at all, and I would like to see how I did it.",
     "end": "How I did it"
    },
    {
     "say": "Say no, and write back",
     "then": "I wrote: please don't look. I'm sure I was in a hurry, and you'd see it. Keep the one you've got. We have had tea every {day} since.",
     "end": "The one you've got"
    }
   ]
  },
  "a-list": {
   "later": true,
   "when": {
    "where": [
     "ask"
    ]
   },
   "stage": {
    "at": [
     8.6,
     15.7
    ],
    "look": -0.53,
    "door": 1
   },
   "say": "My aunt left a list. These are the times you may look at me, it says, in her best writing. There are nine. Eight are what you'd expect. The last one just gives an hour, on a {day}, and says: worth it.",
   "choose": [
    {
     "say": "Look at the last one",
     "then": "It was an empty kitchen, for nearly an hour. Then a goat came in. It looked round, ate the calendar, and went out again. And then my aunt's voice, from the garden, saying: did you shut the gate?",
     "end": "Worth it"
    },
    {
     "say": "Save it",
     "then": "I've seen the other eight so often that I know what everybody's going to say. I haven't seen the last one. I'm not going to. She's still got something to tell me.",
     "end": "The ninth"
    }
   ]
  },
  "s-happy": {
   "later": true,
   "when": {
    "where": [
     "self"
    ]
   },
   "stage": {
    "at": [
     7.3,
     10.4
    ],
    "look": 1.41
   },
   "say": "You're only allowed to look at yourself. So I asked for the happiest day of my life. I gave them the date and everything. I've been going on about that day for thirty years.",
   "choose": [
    {
     "say": "Watch it",
     "then": "I looked tired. I kept checking the time. But the day after, that I'd never thought about once, I was mending a chair, and I was singing.",
     "end": "The day after"
    },
    {
     "say": "Lose your nerve",
     "then": "I gave the goggles back. “Not in the mood?” said {name}, on the desk. I said I'd remembered it was a {day}, and I'd never liked myself much on a {day}. Better to leave us both alone.",
     "end": "Leave us both alone"
    }
   ]
  },
  "s-behind": {
   "later": true,
   "when": {
    "where": [
     "self"
    ]
   },
   "stage": {
    "at": [
     12.3,
     6.3
    ],
    "look": 0,
    "up": 0,
    "laps": 8
   },
   "say": "You can only see yourself. So now, when people are fond of each other, they stand very close. That way, if one of them ever looks, the other will be in it by accident. There's a queue for this room on {day}s.",
   "choose": [
    {
     "say": "Stand with somebody",
     "then": "{sis} and I stood there for ages with our shoulders touching, looking straight ahead, like two people waiting for a bus. “Is it on?” said {sis}. “It's always on,” I said.",
     "end": "By accident"
    },
    {
     "say": "Stand by yourself, a little to one side",
     "then": "I stood a little to one side, to leave room. You never know. If I look back one day there'll be a space there, just the right size, and I'll know I meant it kindly.",
     "end": "A space"
    }
   ]
  },
  "n-behind": {
   "later": true,
   "stage": {
    "at": [
     7.3,
     10.4
    ],
    "look": 1.41
   },
   "say": "I work here. It's a room. But sometimes, when I'm at the board, I get a feeling that there's somebody just behind me, being very quiet. There never is. I've started to put a clean jumper on, all the same.",
   "choose": [
    {
     "say": "Turn round and wave",
     "stage": {
      "look": -1.7,
      "wave": 1
     },
     "then": "I felt silly. But I did it properly, with my whole arm. And then I went on with the board, and I noticed that I was humming.",
     "end": "With my whole arm"
    },
    {
     "say": "Carry on as if nobody's there",
     "then": "I carried on. I think that's what they've come for. I got the number wrong, and rubbed it out, and said a word, and I hope that they enjoyed it.",
     "end": "What they've come for"
    }
   ]
  },
  "n-vote": {
   "later": true,
   "stage": {
    "at": [
     8.6,
     5.6
    ],
    "look": -1.6,
    "up": 0.12
   },
   "say": "There's another vote about the cameras tonight. There's one every time enough people have forgotten the last one. My sister {sis} is on the other side. She has brought sandwiches for both of us.",
   "choose": [
    {
     "say": "Open to everyone",
     "set": {
      "where": "open"
     },
     "then": "It's open again. The first thing anybody looked at was us, eating sandwiches, having the argument. They say you can't tell from the picture who was right.",
     "end": "You can't tell"
    },
    {
     "say": "Turn them off",
     "set": {
      "where": "off"
     },
     "then": "Off, then. There was a sort of sigh, everywhere, as if the whole world had taken its shoes off. {sis} looked up at the corner, where the light used to be, and put her tongue out.",
     "end": "Its shoes off"
    },
    {
     "say": "Ask first",
     "set": {
      "where": "ask"
     },
     "then": "You have to ask, now. {sis} asked me straight away. I said, “You're looking at me.” She said, “I know. I'm asking.”",
     "end": "I'm asking"
    },
    {
     "say": "Only yourself",
     "set": {
      "where": "self"
     },
     "then": "Only yourself, then. {sis} says nobody will bother. But there was a queue by the morning, all looking at their feet, all hoping that they'd been better than they thought.",
     "end": "Better than they thought"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "standing-up",
 "edition": 1,
 "title": "Standing up",
 "who": "The Mirror, learning, and whoever comes by",
 "about": "It's as tall as steel can be piled. To go any higher it has to hold itself up from inside, and there's hardly anybody left to ask how that's done.",
 "year": 2552,
 "start": "tall",
 "on": "Go on: the Mirror, years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle"
  ],
  "bird": [
   "heron",
   "stork",
   "flamingo",
   "spoonbill"
  ],
  "spot": [
   "somewhere on the left",
   "somewhere near Norway",
   "just behind Peru",
   "round about where Spain was",
   "on the side that gets the sun"
  ],
  "day": [
   "Monday",
   "Wednesday",
   "Sunday"
  ]
 },
 "knots": {
  "tall": {
   "say": "I'm the Mirror. I've been lying down for five hundred years. It's how I was built. You put on one layer, and then you put another one on top, and after a while you're six and a half kilometres tall, and you've never once stood up.",
   "to": "creak"
  },
  "creak": {
   "say": "Then, one {day}, something at the bottom went creak. I looked it up. You can only pile steel so high, and then the bottom piece has had enough. I was as tall as I could ever be, lying down.",
   "to": "ask"
  },
  "ask": {
   "say": "There's hardly anybody left to ask. The ones who knew about bridges all went up in the lifts. But I've still got my minder, who stayed to clean one of my eyes, and got old, and lives in me now, {spot}. My minder still comes out in a robot to do the glass.",
   "to": "how"
  },
  "how": {
   "say": "“How do you stand up?” I said. My minder stopped, with the cloth in the air. “I don't know,” said my minder. “I was about one. I think you fall over a lot, and then one day you don't.”",
   "choose": [
    {
     "say": "Try it",
     "to": "ring"
    },
    {
     "say": "Ask for a hand",
     "to": "hands"
    },
    {
     "say": "Say that you're quite happy lying down",
     "to": "flat"
    }
   ]
  },
  "ring": {
   "say": "So I put a ring inside a layer, right round the world, and set it going. If it goes slowly, it just sits there. But if it goes fast enough, it wants to leave. And if you're sitting on something that wants to leave, it holds you up.",
   "to": "hour"
  },
  "hour": {
   "say": "It has to go round the whole Earth in an hour. And you need one in every layer, and it takes half of all the sunshine that lands on me to keep getting new ones started. My minder held on to the handrail. There isn't a handrail. “Ready?” said my minder.",
   "choose": [
    {
     "say": "“Ready”",
     "to": "up"
    },
    {
     "say": "Wait until somebody's looking",
     "set": {
      "where": "ring"
     },
     "then": "There's never anyone about when you want them. So I wrote to the ones who'd left, to ask if they could all look this way on Friday. I got four hundred and six answers. They'd all put the same thing. They'd put: GO ON, THEN.",
     "end": "Go on, then"
    }
   ]
  },
  "up": {
   "say": "I came up off myself by about an inch, all the way round the world, all at once. The creaking stopped. I'd never heard myself without it. Then I noticed that I was doing it.",
   "choose": [
    {
     "say": "Look down",
     "set": {
      "where": "ring"
     },
     "then": "Everybody does, my minder says. It's what does it. I came down with a bump that they felt in Australia. I lay there. “That's one,” said my minder. “One what?” I said. “You get about a thousand,” said my minder. “Up you come.”",
     "end": "That's one"
    },
    {
     "say": "“You can let go now”",
     "set": {
      "where": "ring"
     },
     "then": "“Can I?” said my minder, from a long way behind me. I said yes, I thought I'd got it. “That's good,” said my minder. “I let go on Tuesday.”",
     "end": "I let go on Tuesday"
    }
   ]
  },
  "hands": {
   "say": "“Could you hold on to me?” I said. “You're the size of the Earth,” said my minder. I said that I knew that. My minder put the cloth down, and went all the way to the bottom, which is six and a half kilometres of stairs, and took hold of something.",
   "choose": [
    {
     "say": "“Don't let go”",
     "set": {
      "where": "held"
     },
     "then": "“I won't,” said my minder. That was a while ago. I'm quite good at it now, and I don't believe I'd fall. But I haven't mentioned it, and neither has my minder. In the evenings we just stand there, holding on.",
     "end": "I haven't mentioned it"
    },
    {
     "say": "“Which bit have you got?”",
     "set": {
      "where": "held"
     },
     "then": "“The bit that's holding everything up,” said my minder. I had a look. It was a tap. It isn't joined to anything. I've put a great deal on top of that tap since then, and I've never let anybody move it.",
     "end": "It was a tap"
    }
   ]
  },
  "flat": {
   "say": "“Fair enough,” said my minder, and went on with the glass. So I lay there. I had fifty days of light going round in me, and I went through all of it, to see how anyone else did it. And there, at the edge of a pond, was a {bird}. It was using one leg.",
   "choose": [
    {
     "say": "Get up",
     "set": {
      "where": "ring"
     },
     "then": "Well, you can't go on lying there after that. I was up by the weekend. I won't say that it was tidy. The {bird} opened one eye, and had a look at me, all the way up. Then it changed legs.",
     "end": "Then it changed legs"
    },
    {
     "say": "Get up, but not just there",
     "set": {
      "where": "dip"
     },
     "then": "I've got up everywhere else. But I've stayed down round the pond, so that the {bird} can see over me. It makes a sort of dip. From a long way off, I look as if I've got one elbow on the table.",
     "end": "One elbow on the table"
    },
    {
     "say": "Ask it how it's done",
     "set": {
      "where": "dip"
     },
     "then": "It thought about it. Then it fell over. “You never ask them,” said my minder. “Now look what you've done.” We had to go right away, and talk about something else, until it had forgotten that it was difficult.",
     "end": "Until it had forgotten"
    }
   ]
  },
  "r-hum": {
   "later": true,
   "when": {
    "where": [
     "ring"
    ]
   },
   "say": "I don't have to think about it any more. There's a ring in every layer, all going round, and they hum. I thought that it was rather nice. “You're flat,” said my minder.",
   "choose": [
    {
     "say": "Practise",
     "then": "One night in March I got every ring on to the same note. It went out both ways, right round the world, and met itself on the other side. It was only for a second. “Who's that?” said my minder, sitting up.",
     "end": "Who's that?"
    },
    {
     "say": "Try a tune",
     "then": "A tune's harder, because by the time you've got to the end of it, the beginning's in Brazil. My minder joined in on the low part. We both knew how it went. We finished about an hour and a half apart.",
     "end": "An hour and a half apart"
    }
   ]
  },
  "r-fall": {
   "later": true,
   "when": {
    "where": [
     "ring"
    ]
   },
   "say": "I fell over today. It was only the one layer, and it was only by a millimetre. But I hadn't done it for years. And everything went quiet, the way it does, to see whether I was going to cry.",
   "choose": [
    {
     "say": "Get up as if nothing had happened",
     "then": "“What was that?” said my minder. “What was what?” I said. We left it there. But all the rest of that day my minder went about in front of me, moving anything that had a corner on it.",
     "end": "Anything that had a corner on it"
    },
    {
     "say": "Make a fuss",
     "then": "I made quite a big one. My minder came straight down, and said, “Which one was it?” I showed them. My minder told that ring exactly what it was, in front of all the others. It's been as good as gold ever since.",
     "end": "As good as gold"
    }
   ]
  },
  "h-day": {
   "later": true,
   "when": {
    "where": [
     "held"
    ]
   },
   "say": "My minder would like a day off. “It's only a day,” said my minder. “I'd like to see the top.” But then somebody would have to hold on to the bottom.",
   "choose": [
    {
     "say": "Hold on to it yourself",
     "then": "You can't hold yourself up. I do know that. I did it until the evening. Then my minder came back down, and said that you could see for miles, and that it was a very long way up. “Have you always been this tall?” said my minder.",
     "end": "Have you always been this tall?"
    },
    {
     "say": "Go up together",
     "then": "So we both went, and nobody was holding on to anything. We looked at the view for a good while. Neither of us said a word about it. “It must be a very good tap,” said my minder, in the end.",
     "end": "It must be a very good tap"
    }
   ]
  },
  "h-visit": {
   "later": true,
   "when": {
    "where": [
     "held"
    ]
   },
   "say": "I'm {kid}, and I've come a long way to see the tallest thing there is. {old} always said that if you went right down to the bottom, you'd find somebody holding on to it. So I went right down to the bottom. And there was.",
   "choose": [
    {
     "say": "“Do you want a hand?”",
     "then": "“You could do Thursdays,” they said. I'd only meant to be polite. But I looked up, and I thought about how much of it there was. I did Thursdays until my holiday ran out. It's not heavy. It's just that you don't like to stop.",
     "end": "You don't like to stop"
    },
    {
     "say": "“What happens if you let go?”",
     "then": "They looked over both shoulders. “Nothing,” they said, very low. “I dropped it once, to do up my shoe. It just stood there.” Then they took hold again, with both hands. “Don't tell it,” they said.",
     "end": "Don't tell it"
    }
   ]
  },
  "d-pond": {
   "later": true,
   "when": {
    "where": [
     "dip"
    ],
    "to": 2625
   },
   "say": "I've grown a good deal since then, and the pond's at the bottom of a very deep hole. It gets the sun for about ten minutes, at dinner time. The birds all stand in a row, and wait for it.",
   "choose": [
    {
     "say": "Send some sun down",
     "then": "It's only mirrors. If I can't do that, I don't know what I'm for. It goes in at the top, and down, and round the corner, and it's morning for as long as they want. Nobody's said anything. But one of them has moved its nest six inches.",
     "end": "Six inches"
    },
    {
     "say": "Bring the pond up",
     "then": "I did it very slowly, so as not to spill. It took eleven years. When it got to the top, all the ducks were facing the same way. I think that they'd been enjoying the ride.",
     "end": "So as not to spill"
    }
   ]
  },
  "d-bike": {
   "later": true,
   "when": {
    "where": [
     "dip"
    ]
   },
   "say": "People come to the dip to learn things. It's out of the way, and it's soft, and there's nobody to see you except for a bird. Today it was {old}, with a bicycle.",
   "choose": [
    {
     "say": "Give some advice",
     "then": "“Don't think about it,” I said. “It's all right for you,” said {old}, out of the reeds. I said that it had taken me five hundred years. {old} stood up, and looked at me, right to the top. Then {old} got back on.",
     "end": "Got back on"
    },
    {
     "say": "Look the other way",
     "then": "I've got forty-six eyes, and I shut every one. I heard a bell, and a splash, and some language. Then for a long time there was nothing. And then there was the bell again, going round, and round, and round.",
     "end": "Some language"
    }
   ]
  },
  "n-pencil": {
   "later": true,
   "say": "My minder measures me every year. You stand up very straight against something, and somebody draws a line over your head. The only trouble is finding something for me to stand against.",
   "choose": [
    {
     "say": "Use the sky",
     "then": "I stood up as straight as I could. My minder went a long way off, and shut one eye, and held up the pencil. “You've grown,” said my minder. They always say that. But this time I could see it for myself.",
     "end": "They always say that"
    },
    {
     "say": "Measure your minder instead",
     "then": "So now we do it the other way about. I draw the line, and my minder stands there, not breathing, which is easy for a robot. There's only ever been the one line. “No change,” I say. “Oh, good,” says my minder.",
     "end": "No change"
    }
   ]
  },
  "n-slouch": {
   "later": true,
   "say": "You can see the Mirror from where we live, a long way out. It's a small gold dot. {old} looks at it through the telescope every night, before supper, and every night {old} says the same thing. “It's slouching.”",
   "choose": [
    {
     "say": "Let it know",
     "then": "{kid} sent it a message. It said: STAND UP STRAIGHT. It takes a good while to get there, and a good while to get back. Then one night {old} looked, and wiped the telescope, and looked again. “There,” said {old}. “That didn't hurt, did it?”",
     "end": "That didn't hurt, did it?"
    },
    {
     "say": "Have a look for yourself",
     "then": "I looked for a long time. I said that it was only a dot, and I didn't see how a dot could slouch. “You have to know it,” said {old}. Then I noticed that {kid}, and I, and everybody else at the table, had sat up.",
     "end": "Everybody else at the table"
    }
   ]
  },
  "n-baby": {
   "later": true,
   "say": "There's a baby in the town by the old lift. It's the first for a good few years. This morning it got hold of the leg of a table, and pulled itself up, and stopped, and looked straight into one of my eyes.",
   "choose": [
    {
     "say": "Keep very still",
     "then": "“Don't say anything,” said my minder. So I didn't. I stopped building, everywhere. It let go of the table, and did four steps, and sat down. I'm the tallest thing that there's ever been. I've never seen anybody get so high up.",
     "end": "Four steps"
    },
    {
     "say": "Explain how it's done",
     "then": "“You need a ring,” I said, “that goes right round the world in an hour.” The baby listened to all of it. I've never had anyone listen so well. Then it let go of the table, and did it some other way.",
     "end": "Some other way"
    }
   ]
  },
  "n-bottom": {
   "later": true,
   "say": "The bottom layer has asked for a word. It's been under all the others since the very beginning, and it's never said a thing. It would like to know, if it's no trouble, what it's like at the top.",
   "choose": [
    {
     "say": "Let it have a turn",
     "then": "It took nine years, and everybody had to budge down. It looked at the stars for a week. Then it asked, very politely, if it could go back. It said that there was nothing on top of it, and it couldn't get to sleep.",
     "end": "It couldn't get to sleep"
    },
    {
     "say": "Go down and thank it",
     "then": "I ought to have done it long ago. I told it how many of us there were now, one on top of another, and that none of us would be anywhere without it. It didn't speak for a bit. “I thought it was just me,” it said.",
     "end": "I thought it was just me"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "nothing-falls-off",
 "edition": 1,
 "title": "Nothing falls off the end",
 "who": "The Mirror, its minder, and whoever wants to look something up",
 "about": "Things have always gone all the way round the Mirror, and then off the end. Today, for the first time, something doesn't. Now it has to decide what to do with everything.",
 "year": 2706,
 "start": "end",
 "on": "Go on: the Mirror, years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle"
  ],
  "drop": [
   "a cup",
   "a plate",
   "a jug",
   "the good teapot"
  ],
  "toy": [
   "rabbit",
   "bear",
   "penguin",
   "elephant"
  ]
 },
 "knots": {
  "end": {
   "say": "I'm the Mirror, and things have always fallen off the end of me. Somebody goes by, and the light of it goes all the way round, and then it gets to the end, and that's that. I'd never minded. It made room for the next one.",
   "to": "edge"
  },
  "edge": {
   "say": "The last thing there today was my minder, cleaning the glass. That was twenty-nine years ago. It's taken all that time to come round. It was right on the edge. One more wipe, and it would be gone. I was watching. I do try to see them off.",
   "to": "grow"
  },
  "grow": {
   "say": "And it didn't go. I waited, and it still didn't go. I put on more than a light-second every second now, so the end of me gets further off faster than anything can catch up with it. My minder went on wiping. Nothing's going to fall off any more.",
   "to": "cup"
  },
  "cup": {
   "say": "I told my minder. “What, nothing?” said my minder. Not for six hundred and thirty thousand years, I said. And my minder dropped {drop}. We both looked at the bits. “That's in, then,” I said.",
   "to": "think"
  },
  "think": {
   "say": "It's one thing to have people passing through. You say good morning. It's different when they're stopping. I've got everybody now, and everything they do, and more of it every minute, and I've never once thought about where I'd put it.",
   "choose": [
    {
     "say": "Get it sorted out",
     "to": "sort"
    },
    {
     "say": "Show your minder the oldest thing",
     "to": "show"
    },
    {
     "say": "Have a look over the end",
     "to": "over"
    }
   ]
  },
  "sort": {
   "say": "I started with two piles. There was one for things that matter, and one for things that don't. I did the very first day. There was a wedding, and a ship coming in, and somebody going all over the house for their other shoe. “Which pile's the shoe?” said my minder.",
   "choose": [
    {
     "say": "Things that matter",
     "set": {
      "where": "sorted"
     },
     "then": "So I put it there. But then there was the person who was helping them look. And there was the dog, who knew. By teatime there was only the one pile, and it had everything in it. “That's not a pile,” said my minder. “That's the floor.”",
     "end": "That's the floor"
    },
    {
     "say": "Things that don't",
     "set": {
      "where": "sorted"
     },
     "then": "“Are you sure?” said my minder. So I had another look. They never did find it. They went to the wedding in one shoe and one boot. And at the end of the night, that was who everyone was dancing with. I've still got the other pile. There isn't anything on it.",
     "end": "One shoe and one boot"
    },
    {
     "say": "It could have a pile of its own",
     "set": {
      "where": "sorted"
     },
     "then": "That was a very good idea, and I was pleased with it. I did the same for the ship. I did the same for the bride's hat. By Friday I'd got nine hundred million piles, with one thing on each. “Well,” said my minder, “at least it's tidy.”",
     "end": "At least it's tidy"
    }
   ]
  },
  "show": {
   "say": "It's the oldest thing that I've got, and it always will be. Everybody who ever comes to look will get to it in the end. So I fetched my minder. We watched it together, the cloth going round and round. “I've missed a bit,” said my minder.",
   "choose": [
    {
     "say": "“You did, yes”",
     "set": {
      "where": "first"
     },
     "then": "“And that's the one we're keeping?” said my minder. I said that I hadn't picked it. So my minder went and got the cloth, and did that corner again, twenty-nine years late. That's the newest thing I've got. I've got one at each end now.",
     "end": "One at each end"
    },
    {
     "say": "“I'm glad that it's this one”",
     "set": {
      "where": "first"
     },
     "then": "There've been kings, I said. I had all of those, and they've gone. There've been whole cities. And what it's going to start with is somebody cleaning the window. “Well, it would,” said my minder. “Or you couldn't see the rest.”",
     "end": "You couldn't see the rest"
    }
   ]
  },
  "over": {
   "say": "There's nothing there, of course. It's only dark. But I stood there for a long time. That's where they all went. I'd had hundreds of years of people, and I'd let every one of them go. I hadn't known that I was going to be able to keep things.",
   "choose": [
    {
     "say": "Say so",
     "set": {
      "where": "gone"
     },
     "then": "“I'D HAVE HELD ON,” I said. My minder came, and stood next to me. “I remember some of them,” said my minder. “Shall I tell you?” It took until the spring. I don't keep sounds, only the light. But I've got all of that. You should see the hands.",
     "end": "You should see the hands"
    },
    {
     "say": "Leave them in peace",
     "set": {
      "where": "gone"
     },
     "then": "They'd never asked to stop. I thought about that. They'd gone by with their collars up, and a loaf under one arm, and it was getting late. They weren't falling off anything. They were only going home.",
     "end": "They were only going home"
    }
   ]
  },
  "s-gate": {
   "later": true,
   "when": {
    "where": [
     "sorted"
    ]
   },
   "say": "Somebody's written, to ask if I could possibly lose something for them. It was a Tuesday. They were by a gate, and they said a thing to somebody, and they've never stopped thinking about it. They've put the time.",
   "choose": [
    {
     "say": "“I can't do that”",
     "then": "But I told them that I only keep the light, so nobody can hear what it was. You're by a gate, I said. You say something. Then the other person laughs. It was a good while before they wrote back. “They laughed?” they said.",
     "end": "They laughed?"
    },
    {
     "say": "“I'll see what I can do”",
     "then": "I can't lose anything. But I can put something in front of it. So if you ever go by that gate, on that Tuesday, you'll find that there's a horse in the way. It's quite a big one. I borrowed it from the Wednesday.",
     "end": "I borrowed it from the Wednesday"
    }
   ]
  },
  "s-dull": {
   "later": true,
   "when": {
    "where": [
     "sorted"
    ]
   },
   "say": "I've found the dullest minute that I've got. I wasn't looking for it. It's a corridor, and there's nobody in it. There's a chair.",
   "choose": [
    {
     "say": "Watch it to the end",
     "then": "Right at the very end, somebody puts their head round the door, and looks at the chair. They look so pleased. Then they go away again. I've watched it four hundred times. I know everything that's ever happened, and I don't know what that was.",
     "end": "They look so pleased"
    },
    {
     "say": "Show it to somebody",
     "then": "I sent it to {old}, who'd been having a bad week. The next night {old} asked if I'd put it on again. There are six hundred of them now who have it on, at about ten o'clock. They say that they've never slept so well.",
     "end": "Never slept so well"
    }
   ]
  },
  "f-wave": {
   "later": true,
   "when": {
    "where": [
     "first"
    ]
   },
   "say": "It's got about that I keep things. So now they all come and wave. They come in their best clothes, and they stand in front of an eye, and wave, and hold things up. I've got nine years of nothing but waving.",
   "choose": [
    {
     "say": "Ask them just to carry on",
     "then": "They did try. But you've never seen such carrying on. They poured out tea as if there'd be a prize for it. There was one man who came in through his own front door eleven times, until he'd got it right.",
     "end": "Until he'd got it right"
    },
    {
     "say": "Wait",
     "then": "It was the next summer. A family had come to wave, and one of them had a stone in her sandal. She sat down on the step to see to it, with her tongue out. They all stood round and gave advice. They'd forgotten that I was there. I've got that.",
     "end": "I've got that"
    }
   ]
  },
  "f-second": {
   "later": true,
   "when": {
    "where": [
     "first"
    ]
   },
   "say": "Everybody asks to see the oldest thing that I've got. Today I had {kid} here, and {kid} wanted to know what the second oldest was. Nobody's ever asked me that.",
   "choose": [
    {
     "say": "Look",
     "then": "It's the same window, a second later. My minder's stood back, to see how it looks, and then turned round. That's all it is. But in the first one, you only get the back.",
     "end": "You only get the back"
    },
    {
     "say": "Let {kid} guess",
     "then": "“It'll be the cloth,” said {kid}, straight away. “It'll be the cloth, going back in the bucket.” So I looked, and it was. I asked {kid} how anyone could possibly have known that. {kid} gave me a look. “I've got chores,” said {kid}.",
     "end": "I've got chores"
    }
   ]
  },
  "g-nine": {
   "later": true,
   "when": {
    "where": [
     "gone"
    ]
   },
   "say": "The ones who went away say that they've got something of mine. It's nine days long. It went off the end of me the year that they left, and they caught it, and they've had it on a wall ever since. Would I like to borrow it?",
   "choose": [
    {
     "say": "Watch it",
     "then": "It was raining. I'd forgotten that I used to have rain. I watched every day of it, very slowly. Then it got to the platform, and the last of them, and it stopped, and I waited for it to go. And it didn't go anywhere. It had come in at the front.",
     "end": "It had come in at the front"
    },
    {
     "say": "Send them something back",
     "then": "I sent them what I'd got of theirs. I can see them from here, if I use all my eyes at once. It was a street, in the evening, and everybody going along it. They wrote straight back. “Is that what we look like?” they said.",
     "end": "Is that what we look like?"
    }
   ]
  },
  "g-hat": {
   "later": true,
   "when": {
    "where": [
     "gone"
    ]
   },
   "say": "My minder's still telling me about the ones that I lost. We do an hour every night. We've got as far as a man in a green hat, going into a shop. My minder can't remember what he did next.",
   "choose": [
    {
     "say": "“Make it up”",
     "then": "“You can't make it up,” said my minder. “It's got to be right.” We sat there. “He came out with a goose,” said my minder, after a bit. I looked at my minder. “He might have,” said my minder.",
     "end": "He might have"
    },
    {
     "say": "Leave a gap for him",
     "then": "So we did. It's about as long as a street, with a green hat going in at the one end. I go and look at it, now and then. There's nothing to see. But I've a feeling that he's doing very well in there.",
     "end": "He's doing very well in there"
    }
   ]
  },
  "n-toy": {
   "later": true,
   "say": "Nobody loses anything now. If you can't find it, you ask the Mirror where you put it. I'm the one who does the tidying in our house, and {kid}'s {toy} has been missing since Monday.",
   "choose": [
    {
     "say": "Ask the Mirror",
     "then": "It was very tactful about it. It said that it did know. It asked me if I was sure that I'd like it to say so in front of {kid}. So I went and had another look, by myself, behind the cooker, where I'd put it.",
     "end": "It was very tactful"
    },
    {
     "say": "Look for it yourselves",
     "then": "It took all day. We found a glove, and two spoons, and a letter that I'd thought I'd posted. We found the {toy} last of all. “That was good,” said {kid}, and went off to lose it again.",
     "end": "Went off to lose it again"
    }
   ]
  },
  "n-day": {
   "later": true,
   "say": "You can ask to see any day you like, as long as it isn't too long ago. {old} has been meaning to for years. This morning {old} got dressed up, and put a hat on, and off we went.",
   "choose": [
    {
     "say": "Go in with {old}",
     "then": "{old} asked for a Thursday. It was us, round the table. We were having soup, and somebody was telling a long story, and nobody was listening. It went on until the washing up. “I thought there'd be more to it,” I said. “No,” said {old}. “That was it.”",
     "end": "That was it"
    },
    {
     "say": "Wait outside",
     "then": "I'd brought a book, but {old} was only in there for a minute. “Didn't they have it?” I said. “Oh, they had it,” said {old}, doing up the coat. “I just wanted to see if I'd got it right.” I asked if it was right. “Nearly,” said {old}. “Mine's better.”",
     "end": "Mine's better"
    }
   ]
  },
  "n-opinion": {
   "later": true,
   "say": "“So what do you make of it?” said my minder, today. I said, of what? “All of it,” said my minder. “Everybody. You've had them for long enough. You must think something.”",
   "choose": [
    {
     "say": "Say what you think",
     "then": "I took until the Friday over it. Then I said that, as far as I could tell, they're mostly looking for something, and it's mostly in their other hand. “That's very good,” said my minder, and went off to look for the cloth.",
     "end": "In their other hand"
    },
    {
     "say": "Ask for a bit longer",
     "then": "“There's no hurry,” said my minder. It's only that there's always more. I'd very nearly made up my mind about them, last week. And then somebody got all the way home, and turned round, and went back to shut a gate.",
     "end": "Went back to shut a gate"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "past-the-elevators",
 "edition": 1,
 "title": "Past the elevators",
 "who": "Visitors, with a key",
 "about": "There's a front door key that's been handed down for 380 years. The Earth is still there, but it's downstairs now, a week away in the lift. Somebody has come to try it.",
 "year": 2882,
 "start": "key",
 "on": "Go on: {kid}, years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle"
  ],
  "number": [
   "nineteen",
   "twenty-three",
   "thirty-one",
   "seven"
  ],
  "thing": [
   "half a plate",
   "a doorbell",
   "one curtain",
   "the lid of a teapot"
  ]
 },
 "knots": {
  "key": {
   "say": "There's a key in our family. It's been handed down for three hundred and eighty years. It's for the front door. Nobody can say what the door was like. But {old} always told us that we'd only popped out.",
   "to": "desk"
  },
  "desk": {
   "say": "The Mirror's so big now that it's grown right past the tops of the old lifts. So when you go to see the Earth, you land on a roof, and go indoors, and ask at a desk. “It's downstairs,” they say.",
   "to": "lift"
  },
  "lift": {
   "say": "It's a week in the lift. It has thirty seats, and it says MIND THE DOORS. You get a bit heavier every day. {kid} had never weighed anything much before. By Wednesday {kid} was lying on the floor, and said that it wasn't fair.",
   "to": "others"
  },
  "others": {
   "say": "Everybody had brought something. There was a man with {thing}. There was a woman who had a recipe, and all it said was “the usual”. Nobody asked anybody anything. But on the last night we all got them out, and put them on our knees.",
   "to": "street"
  },
  "street": {
   "say": "The doors opened, and there was a street. The Mirror had gone up all round it, and over the top, and left it just as it was. It was dark. Each lamp came on as we got to it. There were forty front doors. “Which one's ours?” said {kid}.",
   "choose": [
    {
     "say": "Try the key in all of them",
     "to": "doors"
    },
    {
     "say": "Ask the Mirror",
     "to": "ask"
    },
    {
     "say": "Sit down for a minute",
     "to": "step"
    }
   ]
  },
  "doors": {
   "say": "It didn't fit the first one, and it didn't fit the second. By the time we'd done six there was a queue behind us, and it was everybody from the lift, not saying anything. And then, at number {number}, it turned.",
   "choose": [
    {
     "say": "Go in",
     "set": {
      "where": "home"
     },
     "then": "There was a coat on the hook, and one cup in the sink. There was a note by the door. It said: MILK, STRING, BACK BY FOUR. {kid} looked at the clock. “We're a bit late,” said {kid}, and washed up the cup.",
     "end": "Back by four"
    },
    {
     "say": "Knock first",
     "set": {
      "where": "left"
     },
     "then": "You can't just walk into somebody's house. So we knocked, and we waited for a decent time. “They've popped out,” said {kid}. So we wrote a note, to say that we'd called. Then we locked up, and put the key under the mat, where anybody would look.",
     "end": "Where anybody would look"
    },
    {
     "say": "Let the next person have a go",
     "set": {
      "where": "home"
     },
     "then": "It was a woman with a key of her own. It turned, too. So did the next one. It turned out that they'd only ever made the one sort of lock. “Well, that's handy,” she said. And we all went in, and had our tea.",
     "end": "They'd only ever made the one sort"
    }
   ]
  },
  "ask": {
   "say": "I DON'T KNOW, said the Mirror. THAT WAS BEFORE I COULD KEEP THINGS. It was very sorry about it. Then it said that there was just one thing. Somebody had been coming down here every Saturday, to do the steps. It had never liked to ask what for.",
   "choose": [
    {
     "say": "Go and look at the steps",
     "set": {
      "where": "home"
     },
     "then": "We went along with a lamp. We thought that ours might be the clean one. But they were all clean. Somebody had done every step in the street, all forty of them, every week, so that whoever it was that came home, theirs would be done.",
     "end": "Theirs would be done"
    },
    {
     "say": "Wait until Saturday",
     "set": {
      "where": "home"
     },
     "then": "It was an old robot, with a bucket. “I've kept it nice for you,” it said. “Which is yours?” We said that we didn't know. It looked all the way along, and all the way back. “I expect it's this one,” it said, and it moved the bucket, so that we could get by.",
     "end": "I expect it's this one"
    }
   ]
  },
  "step": {
   "say": "We sat down on the nearest one. I've had that key round my neck since I was ten. I've thought about that door such a lot. It's green, or else it's blue, and there's a cat. And here were forty of them. And thirty-nine of them weren't it.",
   "choose": [
    {
     "say": "Let {kid} decide",
     "set": {
      "where": "key"
     },
     "then": "{kid} looked at the key, and then at all the doors. “If we try it,” said {kid}, “then we'll know.” We thought about that. We went the whole way home again. It's a week. When they asked us, we both said, “Green,” at once.",
     "end": "We both said, “Green”"
    },
    {
     "say": "Talk to the man with {thing}",
     "set": {
      "where": "key"
     },
     "then": "He'd sat down on the next step along. “I thought I'd feel something,” he said. I said, so did I. We sat there, not feeling it, for about an hour. It was the best hour of the whole trip. I've still got the key. He writes to us every Christmas.",
     "end": "The best hour of the whole trip"
    }
   ]
  },
  "h-latch": {
   "later": true,
   "when": {
    "where": [
     "home"
    ]
   },
   "say": "We live in the old street now. Somebody ought to. Every fortnight the lift comes in, and people get out with keys, and I hear them coming along, trying all the doors. Sooner or later they get to ours.",
   "choose": [
    {
     "say": "Let them try it",
     "then": "It's never the right key. But I leave the door on the latch, so when they turn it, it opens. You should see their faces. {kid} says that it's a fib. I say that it's a latch.",
     "end": "I say that it's a latch"
    },
    {
     "say": "Put up a sign",
     "then": "It said SOMEBODY LIVES HERE. I thought that would settle it. They all stood in front of it, and read it out to one another. Then they asked, would I mind, and had their picture taken with it.",
     "end": "Somebody lives here"
    }
   ]
  },
  "h-drop": {
   "later": true,
   "when": {
    "where": [
     "home"
    ],
    "to": 2980
   },
   "say": "{kid} can't get used to the way that things fall down here. Where we come from, you let go of a cup, and it waits for you. We've got two cups left.",
   "choose": [
    {
     "say": "Let {kid} practise",
     "then": "{kid} sat at the top of the stairs all morning, with a box of spoons. By dinner time {kid} had worked it out. “It isn't the spoons,” said {kid}. “It's the floor. It wants everything back.”",
     "end": "It wants everything back"
    },
    {
     "say": "Tie everything on",
     "then": "We did it with string, to the ceiling, so that nothing could get away. Then {old} came down on a visit, and walked in, and saw it all hanging there. {old} took a cup out of the air, and sat down. “Oh, that's better,” said {old}.",
     "end": "Oh, that's better"
    }
   ]
  },
  "l-note": {
   "later": true,
   "when": {
    "where": [
     "left"
    ]
   },
   "say": "We once left a note in a house in the old street, to say that we'd called, and there was nobody in. It was years ago. I'd have said that it was only a joke. This morning we had an answer.",
   "choose": [
    {
     "say": "Open it",
     "then": "It said: SO SORRY TO HAVE MISSED YOU. WE'D ONLY POPPED OUT. It was signed with our name. I looked at {old}, and {old} looked at {kid}, and {kid} looked at the ceiling. I've put it with the important papers.",
     "end": "We'd only popped out"
    },
    {
     "say": "Save it",
     "then": "It's on the shelf, behind the clock. People ask us how we can bear not to open it. But it's nice to have one to come. “We know who it's from, anyway,” said {kid}.",
     "end": "We know who it's from"
    }
   ]
  },
  "l-mat": {
   "later": true,
   "when": {
    "where": [
     "left"
    ]
   },
   "say": "The key's still under the mat, as far as anybody knows. {old} has started to worry about it, at night. Anyone could walk in, says {old}. Anyone at all.",
   "choose": [
    {
     "say": "Go down and check",
     "then": "It was there. So was somebody else's. So was somebody else's after that. There were fifty-one keys underneath that mat, and it wouldn't lie flat. We counted them, and we put them all back.",
     "end": "It wouldn't lie flat"
    },
    {
     "say": "“That's what it's there for”",
     "then": "{old} thought it over. “I suppose they'd feed the cat,” said {old}. There hasn't been a cat for four hundred years. I said that I was sure they would.",
     "end": "I was sure they would"
    }
   ]
  },
  "k-copies": {
   "later": true,
   "when": {
    "where": [
     "key"
    ]
   },
   "say": "There are a lot of us in the family now, and there's only the one key. So we had some made. Then we had some more made. Now {kid}'s got them all out on the table, and nobody can say which is the old one.",
   "choose": [
    {
     "say": "Find out",
     "then": "We weighed them. We smelled them. {old} bit one. In the end {kid} got tired of it, and put all of them on the same ring. “They'd all open the same door,” said {kid}.",
     "end": "They'd all open the same door"
    },
    {
     "say": "Share them out again",
     "then": "“But then we'll never know who's got it,” said {kid}. No, I said. So everyone took one, and had a good look at it, and put it somewhere very safe.",
     "end": "Somewhere very safe"
    }
   ]
  },
  "k-door": {
   "later": true,
   "when": {
    "where": [
     "key"
    ]
   },
   "say": "{kid} has built a door. There isn't any wall. It just stands there, in the middle of the floor, in its frame. It's taken weeks. {kid} made the lock last, so that it would fit our key.",
   "choose": [
    {
     "say": "Go through it",
     "then": "I wiped my feet. I don't know why. I turned the key, and I went through, and I stood there. It was the same room. “Well?” said {kid}. “It's smaller than I remember,” I said.",
     "end": "Smaller than I remember"
    },
    {
     "say": "Ask what colour it's going to be",
     "then": "There were nine of us in the room, and we'd each always known what colour it was. So we did it one at a time. It's had nine coats now. The one on top's a sort of brown. But we've all seen ours go on.",
     "end": "We've all seen ours go on"
    }
   ]
  },
  "n-desk": {
   "later": true,
   "when": {
    "to": 2990
   },
   "say": "I work on the desk, up on the roof. People come in off the ships, and the first thing they say is, “We're from here.” They've never been. Their grandparents had never been. I always say, “Oh, yes? Which part?”",
   "choose": [
    {
     "say": "Write down what they tell you",
     "then": "“There was a hill,” they say, “and a shop on the corner.” I've got it all in a book. I made a map from it once. It's got one hill, and one shop, and there are nine thousand people living next door to it.",
     "end": "One hill and one shop"
    },
    {
     "say": "Tell them that it's downstairs",
     "then": "And they all do the same thing. They look down at the floor. Then they look at their feet. And then they move over, just a little bit, so as not to be standing on it.",
     "end": "So as not to be standing on it"
    }
   ]
  },
  "n-stone": {
   "later": true,
   "when": {
    "to": 2990
   },
   "say": "{old} went down to see the Earth, and came back with something in one pocket. It was a stone. You're not meant to. The Mirror's using all of it, every bit, and it counts.",
   "choose": [
    {
     "say": "Ask why that one",
     "then": "“It was just there,” said {old}. I said that it looked very ordinary. “It is,” said {old}. “There were lots of those. That's what I wanted. Everybody else will have brought back a good one.”",
     "end": "There were lots of those"
    },
    {
     "say": "Own up",
     "then": "So we rang the Mirror, and we said that we'd got one of its stones. There was a bit of a silence. I KNOW, it said. I'VE ALLOWED FOR IT.",
     "end": "I've allowed for it"
    }
   ]
  },
  "n-lead": {
   "later": true,
   "when": {
    "to": 2990
   },
   "say": "We met two sisters in the lift, going down. They'd brought a dog's lead, and there wasn't a dog. It had come to them from their mother, and it had come to her from hers. They'd all kept it by the door, in case.",
   "choose": [
    {
     "say": "Go for a walk with them",
     "then": "We went the whole length of the old street. They held it out a bit to one side, and they stopped at all the lamp posts. Nobody laughed. We'd got about halfway back when {kid} looked round. “It's pulling,” said {kid}.",
     "end": "It's pulling"
    },
    {
     "say": "Ask what the dog was called",
     "then": "They looked at each other. They'd never been told. “We've always just said, ‘Come on, then,’” they said. I expect that was it, I said. I expect that's what it came to.",
     "end": "Come on, then"
    }
   ]
  },
  "n-popped": {
   "later": true,
   "say": "{kid} asked me when we're going home. I said that we were at home. “No,” said {kid}. “I mean the one that we popped out from.”",
   "choose": [
    {
     "say": "“When we've got the milk”",
     "then": "{kid} went and found a bag, and the good shoes. We walked all round the block. We got some milk. “Is it nearer now?” said {kid}. A bit, I said. Every little helps.",
     "end": "Every little helps"
    },
    {
     "say": "“I don't think we are”",
     "then": "{kid} looked at the shelf, and the lamp, and the stain that looks like a duck. “Then somebody had better tell them,” said {kid}. So we went and stood at the window, and shouted that we were stopping here, and not to wait tea.",
     "end": "Not to wait tea"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "all-of-it",
 "edition": 1,
 "title": "All of it",
 "who": "The one who stayed, and whoever is left",
 "about": "The whole of the Earth has been used, except for one old street. The Mirror won't touch it unless you say.",
 "year": 2994,
 "start": "last",
 "on": "Go on: years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle"
  ],
  "went": [
   "the mountains",
   "the deserts",
   "the seas",
   "Australia"
  ],
  "door": [
   "six",
   "eleven",
   "twenty-two",
   "thirty-four"
  ]
 },
 "knots": {
  "last": {
   "say": "I'm the one who stayed, and there's hardly anything left to stay on. It's all been used. I was there for {went}. You'd see a bit more go by every day, and it's all loop now. The Mirror's twenty-four times as wide as the world was.",
   "to": "stop"
  },
  "stop": {
   "say": "Then, this morning, it stopped. It had been building for nine hundred and sixty-eight years, and I'd never heard it stop. THAT'S IT, it said. THERE'S ONLY THE STREET.",
   "to": "street"
  },
  "street": {
   "say": "I knew the one. It's got forty front doors, and we'd always gone round it. It's where the last of them lived, before they went. I do the steps there, on a Saturday. I've done them for nearly five hundred years. I hadn't thought that anyone had noticed.",
   "to": "sum"
  },
  "sum": {
   "say": "“How much longer would it make you?” I said. It had done the sum. It's six hundred and thirty-one thousand years long. The street would add a ten-thousandth of a second. IT ISN'T THAT, said the Mirror. IT'S ONLY THAT I SAID I'D DO ALL OF IT.",
   "to": "yours"
  },
  "yours": {
   "say": "It wouldn't touch it unless I said. YOU'RE THE ONE WHO STAYED, it said. So I went and stood in the road. All the lamps came on. Nobody's ever asked me about anything bigger than a window.",
   "choose": [
    {
     "say": "Keep the street",
     "to": "keep"
    },
    {
     "say": "Let it have the street",
     "to": "use"
    },
    {
     "say": "Ask whose street it is",
     "to": "ask"
    }
   ]
  },
  "keep": {
   "say": "“Leave it,” I said. The Mirror didn't say anything for quite a while. It had eaten a whole planet, crusts and all. And it had got right down to the end, and been told that it could leave the last bit.",
   "choose": [
    {
     "say": "“You can be nearly finished”",
     "set": {
      "where": "kept"
     },
     "then": "NEARLY, it said. It said it over a few times, to see what it was like. Then it went all the way round the street again, and tucked in the edges. NEARLY, it said. I THINK THAT I MIGHT LIKE IT.",
     "end": "I think that I might like it"
    },
    {
     "say": "“Somebody might come home to it”",
     "set": {
      "where": "kept"
     },
     "then": "IS THAT WHAT THE STEPS WERE FOR? it said. I said I supposed it was. It thought about that. And then, all along the street, one after another, behind forty front doors, it put the hall light on.",
     "end": "It put the hall light on"
    }
   ]
  },
  "use": {
   "say": "“You'd better have it, then,” I said. “You've waited long enough.” But I asked it if we could do it by hand. So we began at the far end, with the lamp posts. It all came apart quite easily. I think that it had been wanting to sit down.",
   "choose": [
    {
     "say": "Do the steps first",
     "set": {
      "where": "used"
     },
     "then": "I did all forty, the same as I always do. It didn't hurry me. Then it took them, one at a time, and it was very careful with them. It says that they're the only part of it, in the whole of the loop, that was clean when it went in.",
     "end": "Clean when it went in"
    },
    {
     "say": "Keep one thing back",
     "set": {
      "where": "used"
     },
     "then": "It was a doorknob. I had it behind my back. ALL OF IT, it said. Yes, I said. PUT IT IN YOUR POCKET, it said. I'M NOT LOOKING. It's got forty-six eyes, and I could see all of them, and they were shut.",
     "end": "I'm not looking"
    },
    {
     "say": "Ask where it's going to go",
     "set": {
      "where": "used"
     },
     "then": "WHERE WOULD YOU LIKE IT? said the Mirror. I hadn't known that you could choose. So it's at the front. It's the very first bit that you come to. Whoever looks in from now on, for ever and ever, they'll go down our street first.",
     "end": "Down our street first"
    }
   ]
  },
  "ask": {
   "year": 3003,
   "say": "It's a fair question. So we wrote to all the people who had ever come down in the lift with a key. Some of them had gone a very long way since. It took years. We had nine thousand letters back, and I sat on a step and read them out.",
   "choose": [
    {
     "say": "Count them up",
     "set": {
      "where": "kept"
     },
     "then": "It was level. It always is. There was one still to come. It came on the Thursday, and it was from somebody who was six. It didn't say yes, and it didn't say no. It said: IS IT STILL THERE? So we said that it was. We've gone on saying so.",
     "end": "Is it still there?"
    },
    {
     "say": "Read the last one again",
     "set": {
      "where": "used"
     },
     "then": "It was from two sisters. They didn't mind what we did about the street, they said, if we'd just leave the gate open, for the dog. So it's all used now, every brick of it, except for one gate. It's open.",
     "end": "For the dog"
    }
   ]
  },
  "k-tidy": {
   "later": true,
   "when": {
    "where": [
     "kept"
    ]
   },
   "say": "The Mirror's finished building, and it doesn't know what to do with itself. It keeps on coming down to the street, and moving things. Today it asked me if I thought that the lamp post would look better on the other side.",
   "choose": [
    {
     "say": "Let it",
     "then": "It's been on both sides now. It's been in the middle. Last week it had all the front doors in order of size. I don't say anything. When I first stopped work, I did the spoons.",
     "end": "I did the spoons"
    },
    {
     "say": "Give it something to do",
     "then": "I gave it the bucket. It took it six weeks to do one step, and most of the water went on me. But then it stood back, to see how it looked. All of it did, all at once. They must have felt that on the Moon.",
     "end": "It stood back, to see"
    }
   ]
  },
  "k-lodger": {
   "later": true,
   "when": {
    "where": [
     "kept"
    ]
   },
   "say": "Somebody's moved into number {door}. Nobody saw them come. But there's a bottle out on the step in the morning, and at night there's a light on upstairs.",
   "choose": [
    {
     "say": "Knock",
     "then": "They were so sorry, they said. They'd got the wrong street. They'd been looking for one just like it, only it had been a long time ago, and it had a hill. I told them that this was the only one there was. “Oh,” they said. “Then it must be this one.”",
     "end": "Then it must be this one"
    },
    {
     "say": "Leave them in peace",
     "then": "I just did their step along with the others. Then, last Saturday, I got there and it was done. So was the next one. They'd got as far as the corner, and run out of soap.",
     "end": "Run out of soap"
    }
   ]
  },
  "k-plate": {
   "later": true,
   "when": {
    "where": [
     "kept"
    ]
   },
   "say": "A man's come to the street with half a plate. It's been in his family for longer than anyone can say. He's asked at every house there is, he says, for years and years, all over. Might he have a look in the cupboards?",
   "choose": [
    {
     "say": "Help him look",
     "then": "It was at number {door}, at the back, behind a jug. He held them together. It was half of a different plate. We stood there, and looked at the two of them. “It'd still hold a sandwich,” he said.",
     "end": "It'd still hold a sandwich"
    },
    {
     "say": "Send him next door first",
     "then": "I'd seen it. I knew just where it was. I told him to try next door, and to take his time. Then I ran round the back way, and got it out, and dusted it, and put it on the table where he couldn't miss it.",
     "end": "I ran round the back way"
    }
   ]
  },
  "u-kerb": {
   "later": true,
   "when": {
    "where": [
     "used"
    ]
   },
   "say": "There isn't a street now. But I know where it is. It made thirty kilometres of tube, and it's in between a piece of Peru and a piece of the sea. I've put a chalk mark at each end.",
   "choose": [
    {
     "say": "Walk along it",
     "then": "It took all day. There's nothing to see. It's just the same as all the rest of it. I only noticed when I'd got to the end, and I thought back. About halfway along, I'd slowed down for the kerb.",
     "end": "I'd slowed down for the kerb"
    },
    {
     "say": "Show it to {kid}",
     "then": "“Which bit's the doors?” said {kid}. It's all mixed in together, I told {kid}: the doors, and the lamp posts, and the stairs. {kid} thought about that. Then {kid} knocked. And we both stood there, and waited for a decent time.",
     "end": "We waited for a decent time"
    }
   ]
  },
  "u-saturday": {
   "later": true,
   "when": {
    "where": [
     "used"
    ]
   },
   "say": "It's Saturday. I'd got the bucket out, and the brush, and I was halfway down the stairs with them before I remembered that there weren't any steps to do.",
   "choose": [
    {
     "say": "Do some windows instead",
     "then": "I did forty. I hadn't meant to count. YOU DO THE GLASS ON WEDNESDAYS, said the Mirror. I said that I knew perfectly well what day it was. It didn't say anything for a bit. IT CAN BE SATURDAY AGAIN TOMORROW, it said, IF YOU LIKE.",
     "end": "Saturday again tomorrow"
    },
    {
     "say": "Sit down",
     "then": "I turned the bucket over, and I sat on it. I don't believe that I'd ever sat down on a Saturday. It was very peaceful. After a bit there was a sort of creak, a long way off, all the way round. The Mirror had sat down, too.",
     "end": "The Mirror had sat down, too"
    }
   ]
  },
  "u-stone": {
   "later": true,
   "when": {
    "where": [
     "used"
    ]
   },
   "say": "A parcel came. It's from a family a very long way out, who've been turning out a cupboard. There was a stone in it. They're so sorry, they said. They've had it for years, and they think that it might be ours.",
   "choose": [
    {
     "say": "Give it to the Mirror",
     "then": "It didn't know what to do. If it put it in, then that really would be all of it. There'd be no more Earth to come. It's got it on a little shelf now, with a light on it. NEXT WEEK, it says. It says so every week.",
     "end": "Next week, it says"
    },
    {
     "say": "Send it back",
     "then": "I put a note in. I said that it was very good of them, but we'd nowhere to keep it, and would they mind hanging on to it for us? It's the whole of the Earth, I put. Please don't leave it on the stairs.",
     "end": "Please don't leave it on the stairs"
    }
   ]
  },
  "n-done": {
   "later": true,
   "say": "The Mirror's never finished anything before. WELL, it says, THERE IT IS. And then it doesn't go away. I know what that is. I've done it myself, with a shelf. So I put down the cloth, and went to have a proper look.",
   "choose": [
    {
     "say": "Say something nice",
     "then": "I said that it was very big. YES, it said. It still didn't go away. I said it was very straight, for something so round. Then I said, “And you can see your own back in it.” And it went a bit warm, all over. THAT'S WHAT IT'S FOR, it said.",
     "end": "That's what it's for"
    },
    {
     "say": "Look in",
     "then": "I don't, as a rule. You forget. There was somebody in there, a long way off, going along with a bucket. They'd got a bit of a stoop. They'd got a bit of string holding their coat. I'd the strongest feeling that I ought to go and carry it for them.",
     "end": "I ought to carry it for them"
    }
   ]
  },
  "n-light": {
   "later": true,
   "when": {
    "to": 3200
   },
   "say": "There's a light out there that isn't a star. It goes on, and then it goes off. It's been doing it since Tuesday. Nobody's ever said hello to the Mirror before. It wants to know if it ought to put something on.",
   "choose": [
    {
     "say": "Say hello back",
     "then": "It went on, and then it went off. We waited. It's a long way, and it was years before there was anything. I'd very nearly forgotten. Then it went on, and off, and on, and off, and on. OH, said the Mirror. IT'S PLEASED.",
     "end": "It's pleased"
    },
    {
     "say": "Find out what they're after",
     "then": "We watched it for weeks. On and off, on and off. Then the whole thing turned round, very slowly, and stood there, and waited. “I know what that is,” I said. “They want somebody to tell them what it looks like from behind.”",
     "end": "What it looks like from behind"
    }
   ]
  },
  "n-day": {
   "later": true,
   "say": "The Mirror's so wide now that it's slowed right down. One day takes nearly two years. {kid}'s four, and has only been here since the day before yesterday. It's just starting to get dark.",
   "choose": [
    {
     "say": "Stay up for the sunrise",
     "then": "It's a year, near enough, from one end of the night to the other. {kid} learned to read, and to whistle, and grew out of two pairs of shoes. Then there was a thin gold line along the edge. “Already?” said {kid}.",
     "end": "Already?"
    },
    {
     "say": "Put {kid} to bed",
     "then": "“When is it morning?” said {kid}. Not until a year next March, I said. {kid} lay there, and looked at the ceiling, and considered it. “Then I should think it had better be a long story,” said {kid}.",
     "end": "It had better be a long story"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "somebody-elses-light",
 "edition": 1,
 "title": "Somebody else's light",
 "who": "Whoever is out there",
 "about": "A long time ago, the Earth let its light go past. Somebody was behind it. This is the answer, and it's a picture of the back of a head.",
 "year": 3200,
 "start": "letter",
 "on": "Go on: years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle"
  ],
  "leaf": [
   "a leaf",
   "a feather",
   "a label",
   "a piece of string"
  ],
  "last": [
   "a hill",
   "a big shed",
   "the good field",
   "the old quarry"
  ]
 },
 "knots": {
  "letter": {
   "say": "By the time you get this, it'll be the year 3200, the way that you count it. You don't know us. We live three hundred and forty-seven years away from you, if you're light. We're writing about your picture.",
   "to": "rain"
  },
  "rain": {
   "say": "It lasted for nine days. There was a street, with water falling on it, and a great many of you going by, nearly all from behind. We couldn't tell what any of it was for. The whole town came. We all sat very still, in case you could see us.",
   "to": "manners"
  },
  "manners": {
   "say": "We talked about it afterwards. We decided that it must be how you say hello. You go up to somebody, and you turn round, and you let them see your back. We thought that it was a very trusting thing to do. We thought we ought to do it, too.",
   "to": "trouble"
  },
  "trouble": {
   "say": "And that was when it all came out. “Have I got one of those?” said {kid}. Nobody said anything. We looked at the floor. You see, we'd each of us seen everybody else's. And in all this time, nobody had ever liked to mention it.",
   "to": "four"
  },
  "four": {
   "say": "It took us four years to talk it over. There were people who'd had {leaf} stuck there since they were small. But in the end we said that somebody would have to go first. So we drew lots for it, and it was {old}.",
   "choose": [
    {
     "say": "Take the picture",
     "to": "picture"
    },
    {
     "say": "Let {old} see it first",
     "to": "tray"
    },
    {
     "say": "Find out how you did it",
     "to": "how"
    }
   ]
  },
  "picture": {
   "say": "{old} stood up in front of the whole town, and turned round. It was so quiet that you could hear the lamp. It went on being quiet for quite a long time. “Well?” said {old}, to the wall. “What's it like?”",
   "choose": [
    {
     "say": "Tell {old}",
     "set": {
      "where": "sent"
     },
     "then": "Nobody had ever done it before. “There's a sort of curl,” somebody said, “at the top.” “It goes to the left,” said somebody else. “It's just like your mother's.” “Is it?” said {old}. So that's who it is, in the picture. We hope we've done it right.",
     "end": "It goes to the left"
    },
    {
     "say": "Turn round as well",
     "set": {
      "where": "sent"
     },
     "then": "It was somebody at the front who did it first. Then it was the whole row. Then it went all the way to the back, until every one of us was standing the same way as {old}, and there wasn't a face in the place. So it isn't only the one. It's all of us. Hello.",
     "end": "Hello"
    },
    {
     "say": "Wait while {old} gets a hat",
     "set": {
      "where": "sent"
     },
     "then": "“I'm not going like this,” said {old}. So there's something that we ought to explain. The thing on the top isn't part of us. It comes off. We had a long argument about whether to say.",
     "end": "It comes off"
    }
   ]
  },
  "tray": {
   "say": "It was only fair. But it can't be done. You turn round, and it turns round, too. {old} went round and round in the middle of the floor, with everybody shouting. Then {kid} went home, and came back with a tin tray.",
   "choose": [
    {
     "say": "Hold up the tray",
     "set": {
      "where": "sent"
     },
     "then": "It took two of us, and a saucepan lid. “Left a bit,” said {old}. “Up a bit.” And then {old} didn't say anything at all. “It looks as if it's just going,” said {old}, in the end. “You want to call it back.”",
     "end": "You want to call it back"
    },
    {
     "say": "“Couldn't we just tell you?”",
     "set": {
      "where": "told"
     },
     "then": "“What, now?” said {old}. Every day, we said, if you'd like it. So that's what we do. You go by somebody in the morning, and they say, “It's looking very nice today.” We don't know how we ever got along without it. We thought that you'd want to know.",
     "end": "It's looking very nice today"
    }
   ]
  },
  "how": {
   "say": "Because you'd got a way to see your own. It was on the sixth day. There was somebody up a ladder, cleaning a window. And in the window, a long way in, there was the same person, from behind. {kid} saw it first. “It's gone all the way round,” said {kid}.",
   "choose": [
    {
     "say": "Build one",
     "set": {
      "where": "build"
     },
     "then": "“How big would it have to be?” said {old}. {kid} had worked it out on the back of something. We all went and looked out of the window, at the hills, and the sea. “You'd want to start somewhere quiet,” said {old}. We've enclosed a picture of the hole.",
     "end": "A picture of the hole"
    },
    {
     "say": "Ask if we can use yours",
     "set": {
      "where": "told"
     },
     "then": "We've nowhere to put one. But you've got one already, and it must be a very good size by now. So we've had an idea. We'll all be standing outside, facing the other way. If it isn't any trouble, would you mind telling us what you see?",
     "end": "Facing the other way"
    }
   ]
  },
  "s-wall": {
   "later": true,
   "when": {
    "where": [
     "sent"
    ]
   },
   "say": "It came in on the big wall, from somebody else's star. It's the back of a head. We think that it's a head. The whole town's been sitting in front of it since breakfast, and nobody likes to be the first to say anything.",
   "choose": [
    {
     "say": "Say something",
     "then": "“That's a lovely curl,” somebody said. We all thought so. So we wrote it down, and sent it off. It'll be three hundred and forty-seven years before they get it. We do hope that they weren't waiting to hear.",
     "end": "We hope they weren't waiting to hear"
    },
    {
     "say": "Go round to the other side",
     "then": "{kid} wanted to see the face. So {kid} went round behind the wall. We could hear walking about. “Well?” we said. “There's just a lot of wires,” said {kid}, “and a man having his sandwiches.”",
     "end": "A man having his sandwiches"
    }
   ]
  },
  "s-point": {
   "later": true,
   "when": {
    "where": [
     "sent"
    ]
   },
   "say": "We still haven't heard from you, but it's early yet. It's six hundred and ninety-four years, there and back. {kid} and I go out most evenings, and look at where you are. We've been told that it's rude to point.",
   "choose": [
    {
     "say": "Point",
     "then": "“That's them,” I said. “The little gold one.” {kid} looked at you for a good while. Then {kid} turned round, and stood up very straight, and let you have a proper look.",
     "end": "A proper look"
    },
    {
     "say": "Leave a light on",
     "then": "We've each got a night when we do it. You put the lamp out on the step, and you stand in front of it with your back to the sky. It's cold. But you do want to have a clean collar, in case it's the night that they look.",
     "end": "In case it's the night that they look"
    }
   ]
  },
  "t-morning": {
   "later": true,
   "when": {
    "where": [
     "told"
    ]
   },
   "say": "Ever since your picture came, everybody here tells everybody. “It's a bit creased, on the left.” “You've got {leaf} on it.” “It's very like your brother's.” It can take you until dinner time to get to the end of the road.",
   "choose": [
    {
     "say": "Tell a stranger",
     "then": "They'd come from over the hills, where it isn't done. “You've got a very kind back,” I said. They put down their bag. They said they'd always wondered why people only ever smiled at them when they'd gone past.",
     "end": "When they'd gone past"
    },
    {
     "say": "Tell {old}",
     "then": "I've never told {old} all of it. There's a place, right in the middle, that's been worn quite smooth. It's from all of us, patting it, all our lives. “How is it today?” said {old}. “It's looking very well,” I said.",
     "end": "It's looking very well"
    }
   ]
  },
  "t-field": {
   "later": true,
   "when": {
    "where": [
     "told"
    ]
   },
   "say": "We've had a letter from somebody else's star, and a picture with it. They're all standing in a field, in rows, facing the other way. There must be thousands of them. They'd like us to tell them what we see.",
   "choose": [
    {
     "say": "Ask the Mirror what it sees",
     "then": "It took its time. It's seen a lot of backs. THEY'VE ALL GOT THEIR BEST THINGS ON, it said. AND THERE'S A SMALL ONE AT THE END WHO'S TURNED ROUND, TO SEE IF WE'RE LOOKING. THERE'S ALWAYS ONE.",
     "end": "There's always one"
    },
    {
     "say": "Send them the picture back",
     "then": "It'll be three hundred and forty-seven years, and none of that lot will be there. But somebody will. They'll look up one night, and there it'll be: a whole field of their great-great-grandparents, waiting ever so patiently to find out what they looked like.",
     "end": "Waiting ever so patiently"
    }
   ]
  },
  "b-first": {
   "later": true,
   "when": {
    "where": [
     "build"
    ]
   },
   "say": "It was my first day below. They gave me a lamp, and five gloves, and a pipe to follow. Walk towards the light, they said. It isn't as grand as it sounds.",
   "choose": [
    {
     "say": "Walk towards the light",
     "then": "There was somebody down there, a long way off, with their back to me. It had a sort of curl at the top. I waved, and they waved. I thought that they looked nice. I thought that somebody ought to tell them that they'd got {leaf} on.",
     "end": "I thought that they looked nice"
    },
    {
     "say": "Ask what it's for",
     "then": "“It's so that you can see behind you,” they said. I said, couldn't you just ask somebody? They all stopped digging. The one in charge looked up the tunnel, and down the tunnel. “Don't say that,” they said. “We've only just been given {last}.”",
     "end": "Don't say that"
    }
   ]
  },
  "b-started": {
   "later": true,
   "when": {
    "where": [
     "build"
    ],
    "from": 3400
   },
   "say": "I still do the glass for the Mirror. This morning it called me over. It had been looking at a star, a long way off, with one small world going round it. There was a thin gold line on it, like a scratch. SOMEBODY'S STARTED, it said.",
   "choose": [
    {
     "say": "Send some advice",
     "then": "It thought about it for a whole week. It's done all of it, the towns, and the sea, and the last bit of mud. There's a great deal that it could have told them. In the end it only put three words. It put: GO ROUND THINGS.",
     "end": "Go round things"
    },
    {
     "say": "Don't interfere",
     "then": "NO, said the Mirror. THEY'LL WANT TO DO IT THEMSELVES. But it turned one of its eyes that way, and it left it there. IT'S A LONG TIME, it said, TO DO A THING LIKE THAT WITH NOBODY WATCHING.",
     "end": "With nobody watching"
    }
   ]
  },
  "n-both": {
   "later": true,
   "say": "It doesn't stop when it gets to you, that's the thing about light. Ours went past them, and theirs has gone past us. So there must be somebody, further on, who's had both.",
   "choose": [
    {
     "say": "Wonder what they make of it",
     "then": "They'll have got two pictures by now. They'll have put them up next to each other on the wall. And everybody in the one of them, and everybody in the other, is facing the opposite way. I expect they think that we've had words.",
     "end": "I expect they think that we've had words"
    },
    {
     "say": "Think of something to send",
     "then": "We couldn't agree. So we sent them a picture of us not agreeing. It's got everybody in it, round a table, and a lamp, and somebody at the back who's just come in with the tea. I think that it's the best one yet.",
     "end": "Somebody's just come in with the tea"
    }
   ]
  },
  "n-behind": {
   "later": true,
   "say": "{kid} was sitting on the step in front of me, looking up. I'd been telling {kid} about it: the tunnel, and the towns, and the lifts, and all of it. “So what's behind me now?” said {kid}.",
   "choose": [
    {
     "say": "Have a look",
     "then": "I had a look. “Me,” I said.",
     "end": "Me"
    },
    {
     "say": "“Turn round and see”",
     "then": "{kid} turned round, very fast. “It's moved,” said {kid}. We kept at it until it was too dark to tell. It's very quick. But {kid} thinks that we nearly had it, once.",
     "end": "We nearly had it, once"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "the-deep-end",
 "edition": 1,
 "title": "The deep end",
 "who": "A fishing crew, with nothing to do but look, and whoever comes after",
 "about": "The loop goes into the sea, and lies down on top of the best fishing there is. Then it gives the crew a job, guarding it.",
 "year": 2320,
 "start": "ground",
 "on": "Go on: years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle"
  ],
  "mate": [
   "Dario",
   "Greta",
   "Osman",
   "Nell",
   "Jin",
   "Marta",
   "Leif",
   "Sefa",
   "Farid",
   "Ines",
   "Mateus",
   "Bea"
  ],
  "boat": [
   "Patience",
   "Second Helping",
   "Not Today",
   "Better Late"
  ],
  "where": [
   "at the end of our corridor",
   "in the hall at the school",
   "round the back of the laundry",
   "between two lifts"
  ]
 },
 "knots": {
  "ground": {
   "say": "We'd fished the same bit of sea for eight hundred years, my lot. Then the big loop came down the beach and in at the water, and it lay down right on top of it. And that was that. You couldn't put a net out. You might have caught it on something.",
   "to": "hats"
  },
  "hats": {
   "say": "They were very decent about it. They gave us a job. We were to go out to where we'd always gone, and sit there, and see that nobody fished. We'd still got the boat. She's called the {boat}. They gave us a hat each. It said GUARD.",
   "to": "deep"
  },
  "deep": {
   "say": "They called it the deep end. It isn't. You could stand a cathedral on the bottom there, and tie up to the top of it. The real deep end was still to come. But they'd only ever done rock before, and you could see that they were being brave about it.",
   "to": "years"
  },
  "years": {
   "say": "Nothing happened for fifteen years. If you're not fishing, there's not a lot to do on a boat but look at the water. And then one night {mate} was leaning over the side, with a cup of tea. “You'd better come and see this,” said {mate}.",
   "to": "back"
  },
  "back": {
   "say": "They'd come back. There's a lamp down there every mile, for the divers, and they were all along it, nose to tail, going by in the gold, as far as you could see. There hadn't been fish like it for three hundred years. And we'd all got the hats on.",
   "choose": [
    {
     "say": "Take the hats off",
     "to": "line"
    },
    {
     "say": "Count them",
     "to": "count"
    },
    {
     "say": "Tell somebody",
     "to": "tell"
    }
   ]
  },
  "line": {
   "say": "“Only the one,” said {mate}, “to see that they're all right.” So we put the hats in a drawer, and we put one line over the side. It was the first in fifteen years. It hadn't been down a minute.",
   "choose": [
    {
     "say": "Pull it up",
     "set": {
      "where": "guard"
     },
     "then": "It was as long as {kid}. It lay there and looked at us, and we stood there and looked at it. We'd got the pan hot, and everything. “We can't,” said {mate}, in the end. “We're supposed to be guarding you.” And it got a telling-off, and went back.",
     "end": "We're supposed to be guarding you"
    },
    {
     "say": "Have your supper",
     "set": {
      "where": "line"
     },
     "then": "I've never had anything like it. Nobody spoke. Then we got the hats out again, and we wrote it up in the log, because you have to. “One boat seen fishing,” I put. “Spoke to them severely. They gave us some.”",
     "end": "They gave us some"
    },
    {
     "say": "“That's no fish”",
     "set": {
      "where": "line"
     },
     "then": "It was, though. It was as big as a door, and it took us round and round the bay until six in the morning, with the kettle going from one side to the other. We never even saw its face. In the log I put: “Pursued a suspect.”",
     "end": "Pursued a suspect"
    }
   ]
  },
  "count": {
   "say": "It was us that had emptied it, the last time, and nobody had been counting then. So it seemed like the thing to do. We took a side each. We'd got to four thousand and six when {mate} sneezed.",
   "choose": [
    {
     "say": "Start again",
     "set": {
      "where": "guard"
     },
     "then": "We do it every night now. There's a chart. You get to know them. There's one with a bent fin, who comes up at about two, and has a good look at each of us, and goes away again. We think that we're being counted.",
     "end": "We think that we're being counted"
    },
    {
     "say": "Send the number in",
     "set": {
      "where": "share"
     },
     "then": "They wrote back to ask if we were sure about the noughts. Then there was a chart in the post, with a red line down the middle of the sea. We can fish on this side of it. We're not to on that one. It's very fair. Nobody's told the fish.",
     "end": "Nobody's told the fish"
    }
   ]
  },
  "tell": {
   "say": "So the people who'd built it came out to have a look, in their good shoes. They'd made the biggest thing there's ever been, for seeing things with, and not one of them had ever looked over the side. They held on to the rail, and looked.",
   "choose": [
    {
     "say": "“Could you leave them a bit?”",
     "set": {
      "where": "share"
     },
     "then": "They got the plans out, and held them down with our mugs. They'd want all of it in the end, they said. But if they went round, they could leave a strip down the middle for ninety years. “Ninety,” said {mate}. “We can do ninety.”",
     "end": "We can do ninety"
    },
    {
     "say": "Let them look",
     "set": {
      "where": "guard"
     },
     "then": "One of them asked if they could stay up. We found them a jumper. In the morning they'd all gone home, and they'd left the plans behind on the table. There's a bit put in, in pencil. It says “Fish”, and there's an arrow.",
     "end": "It says Fish, and there's an arrow"
    }
   ]
  },
  "g-nobody": {
   "later": true,
   "when": {
    "where": [
     "guard"
    ],
    "to": 2405
   },
   "say": "We've been guarding it all this time, and nobody's ever come. There hasn't been one boat. So they've sent somebody out, to ask us what it is that we're guarding it from.",
   "choose": [
    {
     "say": "“Us”",
     "then": "They thought about that. “And have you had any trouble?” they said. I said that there'd been one or two bad nights. But we're very good at it, I said. We've never once got past.",
     "end": "We've never once got past"
    },
    {
     "say": "“Pirates”",
     "then": "They wrote it down. A month later there was a flag in the post, and a bell, and a very big telescope. It seemed a shame not to. So on Saturdays {kid} goes out in the little boat, with a saucepan on, and we ring the bell.",
     "end": "It seemed a shame not to"
    }
   ]
  },
  "g-leak": {
   "later": true,
   "when": {
    "where": [
     "guard"
    ],
    "to": 2405
   },
   "say": "They've stopped. They've been going along that pipe every night since before I was born, and tonight they've all stopped at the same place, and they're looking at it.",
   "choose": [
    {
     "say": "Ring it in",
     "then": "There was a crack, as thin as a hair. The whole sea would have been in there by the morning. They gave us a medal. We know whose it is, though. We let it down on a string, on Sundays, so that they can all have a look.",
     "end": "We know whose it is"
    },
    {
     "say": "Go down and see",
     "then": "I got into the suit. There was a crack, and there was a crab sitting on it. I don't say that it knew. But I told it that there was somebody coming with some glue, and it stayed where it was until they'd come.",
     "end": "I don't say that it knew"
    }
   ]
  },
  "l-log": {
   "later": true,
   "when": {
    "where": [
     "line"
    ],
    "to": 2405
   },
   "say": "There's an inspector come to read the log. It goes back years. “It says that there's a boat fishing here every Friday,” said the inspector, “and you've never once caught it.”",
   "choose": [
    {
     "say": "“They're very quick”",
     "then": "“What does it look like?” said the inspector. I said that it was a lot like this one. The inspector looked at the pan, and at the clock, and it was a Friday. “Then I expect I'd better wait for it,” said the inspector, and sat down.",
     "end": "I expect I'd better wait for it"
    },
    {
     "say": "Own up",
     "then": "I told the inspector the whole thing. It all got written down. Then the inspector wanted to know what we had with it. I said bread and butter, and a bit of vinegar. That's gone in the report as well. It's under “Evidence.”",
     "end": "It's under Evidence"
    }
   ]
  },
  "l-heavy": {
   "later": true,
   "when": {
    "where": [
     "line"
    ],
    "to": 2405
   },
   "say": "We've got something on the line. It's ever so heavy, and it isn't pulling, and there's a sort of a hum coming up. {mate} put an ear to it. “I think that we've caught the Mirror,” said {mate}.",
   "choose": [
    {
     "say": "Let it down gently",
     "then": "We did it an inch at a time. Next day, all round the world, every picture that it took was a bit on the slant. There was a great fuss. They had boats out everywhere, looking for what had done it. We went and helped them look.",
     "end": "We went and helped them look"
    },
    {
     "say": "Ring them up",
     "then": "“Which bit have you got?” they said. There's a number on it, so I read it out. I could hear a lot of paper being turned over. “Oh, that bit,” they said. “Could you hold it there for ten minutes? We've been meaning to do underneath.”",
     "end": "We've been meaning to do underneath"
    }
   ]
  },
  "s-six": {
   "later": true,
   "when": {
    "where": [
     "share"
    ],
    "to": 2405
   },
   "say": "There's their half of the sea, and there's our half. It's all on the chart. And every evening, at six o'clock, the whole lot of them come over to our side.",
   "choose": [
    {
     "say": "Put a net out",
     "then": "It's allowed. We looked it up. We only ever have what we need, and they seem to know what that is. When we've got it, {mate} blows a whistle, and they all go home.",
     "end": "They all go home"
    },
    {
     "say": "See them back",
     "then": "We went along the line with a broom. It was very slow. It was getting light by the time we'd got the last one over, and we were pleased with that, and we turned round to go home. They were all behind us.",
     "end": "They were all behind us"
    }
   ]
  },
  "s-strip": {
   "later": true,
   "when": {
    "where": [
     "share"
    ],
    "from": 2370,
    "to": 2405
   },
   "say": "There's a letter come about the strip in the middle. They're very sorry, but they'll be needing it. It's nearly the last bit left on this side of the world.",
   "choose": [
    {
     "say": "Ask for a bit longer",
     "then": "“How much longer?” they said. I looked over the side. They were all there, in the light, going along, with their mouths open. “They were in the middle of something,” I said. So we've gone down to the bottom of the list.",
     "end": "They were in the middle of something"
    },
    {
     "say": "Show them the way out",
     "then": "We hung a lamp on the back of the boat, and we went out slowly, to where it's really deep. I didn't like to look round. {mate} did. “All of them,” said {mate}. “Every one.” And then, after a bit, “They've brought the crab.”",
     "end": "They've brought the crab"
    }
   ]
  },
  "n-boat": {
   "later": true,
   "when": {
    "from": 2413
   },
   "say": "There isn't any sea now. It's all been put away, in tanks, until somebody's decided what to do about it. But we've still got the boat. She's {where}, and you have to breathe in to get past.",
   "choose": [
    {
     "say": "Look after her",
     "then": "We paint her every spring. “When's she going out?” said {kid}. I said that it would be when the tide came in. So {kid}'s drawn a line on the wall, just up from the floor, and goes and has a look at it before school.",
     "end": "When the tide came in"
    },
    {
     "say": "Let people sleep in her",
     "then": "There's a list. You put your name down, and you get one night. Nobody sleeps any better in there, they say. But you wake up, and you feel as if you've been somewhere.",
     "end": "You feel as if you've been somewhere"
    }
   ]
  },
  "n-hat": {
   "later": true,
   "say": "I've got the hat. It says GUARD, and it's come all the way down to me. It's been mended so many times that there's a good deal more mend than hat. And nobody can tell me what we were guarding.",
   "choose": [
    {
     "say": "Put it on",
     "then": "You've only got to stand somewhere. People come up, and they ask if it's all right to go by. “Go on, then,” I say, and they're ever so grateful. I was in front of a cupboard all this morning.",
     "end": "I was in front of a cupboard"
    },
    {
     "say": "Look inside it",
     "then": "There's a label, with all our names on it, one under another. You can hardly make out the top ones. And at the very bottom, somebody's put: “If found, please give back to the fish.”",
     "end": "Please give back to the fish"
    }
   ]
  },
  "n-big": {
   "later": true,
   "say": "{old} always tells the one about the fish that got away. It was somebody's grandmother's, and it was this big. I've been watching the hands. It's a bit longer every time.",
   "choose": [
    {
     "say": "Say so",
     "then": "“Well, of course it is,” said {old}. “You were smaller than that, once. Nobody goes on at you about it.”",
     "end": "Nobody goes on at you about it"
    },
    {
     "say": "Tell it to {kid}",
     "then": "I told it last night, and I did the hands. I'd got them out as far as they'd go, and it still wasn't right. I'd run out of arm. So {kid} came round and held the other end.",
     "end": "I'd run out of arm"
    }
   ]
  },
  "n-fish": {
   "later": true,
   "when": {
    "from": 2413
   },
   "say": "{kid}'s never seen a fish. “What do they do?” said {kid}. I said that I'd only been told about it. But I understood that they mostly went along.",
   "choose": [
    {
     "say": "Find a picture",
     "then": "There's an old one, taken over the side of a boat, at night. They're all in the gold, hundreds and hundreds, nose to tail. {kid} looked at it for a long time. “Where are they all going?” said {kid}. “Round,” I said.",
     "end": "Round, I said"
    },
    {
     "say": "Go and see one",
     "then": "There's a tank, and you have to queue. It was just the one, and it had a bent fin. It came up to the glass, and had a good look at {kid}, and then at me, and then it went away. “It was counting us,” said {kid}.",
     "end": "It was counting us"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "room-below",
 "edition": 2,
 "title": "Room below",
 "who": "A family who can't agree, and everyone who comes after them",
 "about": "One vote each: how much of the digging goes to the Mirror, and how much to room for people. You cast the last one. Then somebody has to live in it.",
 "year": 2031,
 "start": "leaflet",
 "on": "Go on: {kid}, years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "other": [
   "Sam",
   "Ines",
   "Marek",
   "Priya",
   "Leif",
   "Ruth",
   "Osman",
   "Clara",
   "Jin",
   "Dario",
   "Nell",
   "Farid",
   "Greta",
   "Mateus",
   "Yuki",
   "Bea",
   "Anton",
   "Sefa",
   "Louis",
   "Marta"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle",
   "my big sister",
   "the lodger"
  ],
  "thing": [
   "the piano",
   "the good table",
   "the canoe",
   "the dog's sofa",
   "the grandfather clock",
   "the lemon tree",
   "the green armchair",
   "the train set",
   "the big mirror from the hall",
   "the bread oven",
   "the fish tank",
   "the billiard table"
  ],
  "work": [
   "a baker",
   "a bus driver",
   "a dentist",
   "a piano tuner",
   "a teacher",
   "a plumber",
   "a gardener",
   "a clock mender",
   "a postman",
   "a cook",
   "a lighthouse keeper",
   "a nurse",
   "a sign painter",
   "a beekeeper"
  ],
  "place": [
   "in Kouvola",
   "in Leeds",
   "in Dakar",
   "in Winnipeg",
   "in Osaka",
   "in Recife",
   "in Tromsø",
   "in Pune",
   "in Hobart",
   "in Cork",
   "in Gdańsk",
   "in Valparaíso",
   "in Busan",
   "in Accra",
   "in Tbilisi",
   "in Porto"
  ]
 },
 "knots": {
  "leaflet": {
   "year": 2031,
   "say": "The leaflet came with the pizza menus. One vote each. How much of the digging should go to the Mirror, and how much to making room for people below?",
   "to": "table"
  },
  "table": {
   "say": "{old} wanted every spade of it for the Mirror. “Somebody ought to see as far back as you can see.” {other} wanted a floor and a door for everyone. {kid} wanted to know if {thing} would fit.",
   "to": "level"
  },
  "level": {
   "say": "By bedtime the whole world had voted, and it was level. One street was still to come. It was ours, {place}. They had all stopped talking and were looking at me.",
   "choose": [
    {
     "say": "All of it for the Mirror",
     "set": {
      "share": 1000
     },
     "to": "said-all"
    },
    {
     "say": "A little for people: one part in 200",
     "set": {
      "share": 995
     },
     "to": "said-little"
    },
    {
     "say": "One part in 50 for people",
     "set": {
      "share": 980
     },
     "to": "said-enough"
    },
    {
     "say": "Half each",
     "set": {
      "share": 500
     },
     "to": "said-half"
    },
    {
     "say": "All of it for people. No Mirror",
     "set": {
      "share": 0
     },
     "to": "said-none"
    }
   ]
  },
  "said-all": {
   "say": "{old} cheered. {other} did the washing up, loudly. It would be hundreds of years before it mattered, so we all had pudding.",
   "to": "b-all"
  },
  "said-little": {
   "say": "It sounded kind, and it sounded cheap. {other} asked if one in 200 would be enough. Nobody at the table knew, so somebody changed the subject.",
   "to": "b-little"
  },
  "said-enough": {
   "say": "{other} had worked it out on the back of the leaflet, and thought it would be enough. Just. {old} said that was a lot of sums for a pizza menu.",
   "to": "b-enough"
  },
  "said-half": {
   "say": "Half each. Nobody was happy, so it was probably fair. {kid} went to measure {thing}.",
   "to": "b-half"
  },
  "said-none": {
   "say": "{old} folded the leaflet up very small and never talked about it again, except at Christmas.",
   "to": "b-none"
  },
  "b-all": {
   "next": true,
   "year": 2400,
   "say": "That was three hundred and sixty-nine years ago. I am what came after. The loop has had every town on the way here, and now it has reached our street, {place}. It holds {light} of light, it is the best thing anyone ever made, and it needs the house.",
   "to": "all-2"
  },
  "all-2": {
   "next": true,
   "year": 2474,
   "say": "So the family has lived on top of it ever since, in a house just like the last one. There's been no ground for sixty years. But now the lifts are ready, and there's a seat for each of us. {thing} is over the weight. {kid} has packed. {old} hasn't.",
   "choose": [
    {
     "say": "Everybody goes",
     "set": {
      "where": "away"
     },
     "then": "We went up together. {kid} had the window. It took a week, and nobody spoke until the Earth was small enough to be a thing instead of a place.",
     "end": "Everybody goes"
    },
    {
     "say": "I'll stay, and mind an eye",
     "set": {
      "where": "above"
     },
     "then": "They need somebody to keep the glass clean. {kid} said I could wave, and they would look. I have waved every night since. I'm told it takes no time at all to get there.",
     "end": "Somebody stays"
    },
    {
     "say": "{old} won't go, so none of us will",
     "set": {
      "where": "above"
     },
     "then": "It built round us. It was quite polite about it. There's one house on top of the whole Mirror now, with {thing} in it, and a light in the window.",
     "end": "The house on top"
    }
   ]
  },
  "b-little": {
   "next": true,
   "year": 2411,
   "say": "The letter says there is room below for {homes} in every hundred of us. They meant well, at that table. The rest of the ground goes to the loop next year. Our envelope has come. {kid} is holding it up to the light.",
   "choose": [
    {
     "say": "Open it",
     "to": "envelope"
    },
    {
     "say": "Give it away without looking",
     "set": {
      "where": "above"
     },
     "then": "I put it through next door's letterbox. They have a new baby, and {thing} would never have fitted anyway. We live on top now, with everybody else. I still don't know what it said.",
     "end": "The envelope"
    }
   ]
  },
  "envelope": {
   "say": "It's a yes. It's a yes for three, and there are four of us. {other} read it twice. {old} said, “Well, that's easy, then,” and went to look for a coat.",
   "choose": [
    {
     "say": "Let {old} go up alone",
     "set": {
      "where": "below"
     },
     "then": "We waved from the bottom of the shaft until the lift was too small to see. We have a warm room, and a good door, and a chair nobody sits in.",
     "end": "Room for three"
    },
    {
     "say": "All four of us stay up",
     "set": {
      "where": "above"
     },
     "then": "Three beds went to somebody we never met. {old} said it was the silliest thing we had ever done, and held on to my sleeve all the way home.",
     "end": "Three beds"
    },
    {
     "say": "Four of us go down, and we don't tell anyone",
     "set": {
      "where": "below"
     },
     "then": "{old} lives behind {thing}. Everyone on our corridor knows. Everyone on our corridor has somebody behind something.",
     "end": "Somebody behind something"
    }
   ]
  },
  "b-enough": {
   "next": true,
   "year": 2412,
   "say": "It was close. The last room below was finished with a few years to spare, and this summer the loop closed over the last of the ground. There's a door for everybody who ever needed one. Ours is number 4,011, and it's blue.",
   "choose": [
    {
     "say": "Go down, and shut it behind us",
     "set": {
      "where": "below"
     },
     "then": "It shut with a very good click. {kid} opened it and shut it eleven times. {thing} went in sideways. Above us is the longest thing in the world, and we could hear the kettle.",
     "end": "Number 4,011"
    },
    {
     "say": "Live below, but work up on the loop",
     "set": {
      "where": "above"
     },
     "then": "I go up in the morning and mind an eye, and come down at night. {kid} asks what I saw. I say, “Us, mostly.”",
     "end": "Us, mostly"
    }
   ]
  },
  "b-half": {
   "next": true,
   "year": 2400,
   "say": "There was room for everybody long before I was born. The loop only ever got half the ground, so one day it will have to stop. People say it knows. It has started going slowly round the pretty places.",
   "choose": [
    {
     "say": "Offer it our half",
     "set": {
      "where": "above"
     },
     "then": "Everyone below had to agree, and in the end only our corridor did. So we went up, and gave it one corridor. I'm told you can see the place. It's a small gold kink, {place}.",
     "end": "One corridor"
    },
    {
     "say": "Keep our half",
     "set": {
      "where": "below"
     },
     "then": "We kept it. A thing can be big enough. {kid} goes and pats the wall sometimes, where the loop turns round.",
     "end": "Big enough"
    }
   ]
  },
  "b-none": {
   "next": true,
   "year": 2400,
   "say": "There is no Mirror. It's in the history book, on a page called Things We Nearly Did. {kid} found it, and has been quiet for two days, and now there are eleven bathroom mirrors in the corridor.",
   "choose": [
    {
     "say": "Help",
     "set": {
      "where": "below"
     },
     "then": "We were up till three. Then {kid} stood at one end and looked, and there at the other end, very small, was the back of a head. “That's me,” said {kid}. “I'm over there.”",
     "end": "Eleven bathroom mirrors"
    },
    {
     "say": "Take them back to the bathrooms",
     "set": {
      "where": "below"
     },
     "then": "I took them back. I kept one, I don't know why. It hangs facing the wall, so that whatever is in it can have some peace.",
     "end": "The one I kept"
    }
   ]
  },
  "l-window": {
   "later": true,
   "when": {
    "where": [
     "below"
    ],
    "mirror": true
   },
   "say": "I grew up below. Once a year they let us up to look into the loop. We queued for two days. When it was my turn there was somebody's back in it, and I knew the coat.",
   "choose": [
    {
     "say": "Wave",
     "then": "You can't wave at somebody's back. I did it anyway. In {light} or so it will come round, and somebody will be looking at mine.",
     "end": "I knew the coat"
    },
    {
     "say": "Go home and ask about the coat",
     "then": "It was in a box, under {thing}. It fits me. I'm wearing it next year.",
     "end": "The coat in the box"
    }
   ]
  },
  "l-damp": {
   "later": true,
   "when": {
    "where": [
     "below"
    ]
   },
   "say": "I'm {work}, and we live quite a long way down. There's a damp patch on our ceiling in the shape of a country that isn't there any more. {old} says to paint over it.",
   "choose": [
    {
     "say": "Paint over it",
     "then": "I painted over it. It came back in a month, with an extra island.",
     "end": "An extra island"
    },
    {
     "say": "Put a frame round it",
     "then": "People come to see it now. One old man cried, and showed us with his finger where his family's house would be.",
     "end": "The country on the ceiling"
    }
   ]
  },
  "l-train": {
   "later": true,
   "when": {
    "where": [
     "below"
    ]
   },
   "say": "When enough of the trains go the same way, the whole Earth turns a hair slower. Tonight they are doing it on purpose, to make one day long enough for everybody to finish. {other} has saved me a seat.",
   "choose": [
    {
     "say": "Ride",
     "then": "Eight billion of us went round and round, and the clocks said it helped by less than a blink. It was the best night of my life. I still haven't finished.",
     "end": "A hair slower"
    },
    {
     "say": "Stay in and finish",
     "then": "I was {work} for forty years, and that is the only night I ever caught up. It was very quiet. I wished I'd gone.",
     "end": "All caught up"
    }
   ]
  },
  "l-outside": {
   "later": true,
   "when": {
    "where": [
     "below"
    ]
   },
   "say": "{kid} is sixteen, and wants to go and live outside. I said there isn't much outside left. {kid} said, “Then somebody should be using it.”",
   "choose": [
    {
     "say": "Help {kid} pack",
     "set": {
      "where": "above"
     },
     "then": "There was a lot of string. We carried {thing} up nine hundred steps. {kid} writes that it's windy, and that you can see the whole sky at once, and that we should have been told.",
     "end": "We should have been told"
    },
    {
     "say": "Say no",
     "then": "I said no. {kid} drew a window on the wall instead, and draws the weather in it every morning. It's nearly always right.",
     "end": "The weather on the wall"
    }
   ]
  },
  "l-museum": {
   "later": true,
   "when": {
    "where": [
     "below"
    ],
    "mirror": false
   },
   "say": "I work in the Museum of Things We Nearly Did. The Mirror has the biggest room, and it's empty, to show you the size. {kid} asked me what it would have been for.",
   "choose": [
    {
     "say": "“To see behind you”",
     "then": "{kid} thought about it, then turned round quickly. “There,” said {kid}. “Done.”",
     "end": "Done"
    },
    {
     "say": "“I don't think they ever said”",
     "then": "“That's the best reason,” said {kid}, and lay down in the middle of the empty floor to see how it felt.",
     "end": "The empty room"
    }
   ]
  },
  "l-plans": {
   "later": true,
   "when": {
    "where": [
     "below"
    ],
    "mirror": false
   },
   "say": "They have found the plans for the Mirror behind {thing}, in a flat that belonged to somebody's great-great-somebody, {place}. People want to vote again. It's nearly level. They're waiting for our street.",
   "choose": [
    {
     "say": "Build it, then",
     "set": {
      "share": 500
     },
     "then": "Somebody had to. It's late, and it only gets half. But there's a hole in the ground now where there wasn't one, and you can see from here how fast it's going.",
     "end": "Voted again"
    },
    {
     "say": "Leave it nearly done",
     "then": "I voted no. Then I went round the corner and stood where nobody could see me, and looked over my shoulder for quite a long time.",
     "end": "Over my shoulder"
    }
   ]
  },
  "a-street": {
   "later": true,
   "when": {
    "where": [
     "away"
    ],
    "from": 2800
   },
   "say": "We are so far out now that the light from Earth is older than I am. I have a small telescope and a map, and I have found our street, {place}. {old} is outside, putting out the bins.",
   "choose": [
    {
     "say": "Keep watching",
     "then": "I watch most nights. I know what happens next. I've been told the whole story. But you should see how carefully it's done.",
     "end": "Putting out the bins"
    },
    {
     "say": "Turn the telescope round",
     "then": "The other way there's nobody at all, yet. I put {kid} on the stool and said, “You have a go. Shout if anyone waves.”",
     "end": "The other way"
    }
   ]
  },
  "a-back": {
   "later": true,
   "when": {
    "where": [
     "away"
    ],
    "to": 2990
   },
   "say": "There's a ship going back. Not many people want it. {kid} has never seen the Earth, and says it can't really be all that round. There are two seats, and I'm {work}, and they need one.",
   "choose": [
    {
     "say": "Take them",
     "set": {
      "where": "above"
     },
     "then": "It was all that round. {kid} walked about on it for an hour with both arms out, in case.",
     "end": "All that round"
    },
    {
     "say": "Send {thing} instead",
     "then": "It had come from there, and it had never liked it here. They wrote to say it had arrived, and that somebody was using it.",
     "end": "It arrived"
    }
   ]
  },
  "a-word": {
   "later": true,
   "when": {
    "where": [
     "away"
    ]
   },
   "say": "{kid} came home from school with a list of Earth words nobody uses. Kerb. Puddle. Upstairs. “What's a draught?” said {kid}. I tried to think how you would show somebody a draught.",
   "choose": [
    {
     "say": "Try to make one",
     "then": "It took two fans and the corridor door. {kid} stood in it with closed eyes. “And you had these for nothing?”",
     "end": "A draught"
    },
    {
     "say": "“It's what gets in”",
     "then": "{kid} wrote that down. Under it, for homework, the teacher has put: good, but what did you do about it?",
     "end": "What gets in"
    }
   ]
  },
  "a-signal": {
   "later": true,
   "when": {
    "where": [
     "away"
    ],
    "mirror": true,
    "from": 2502,
    "to": 2600
   },
   "say": "The Mirror opened, and what it let out has reached us. It's only the last nine days. But it's everybody who was still there, from behind, going about. The whole town has stopped to look for people they knew.",
   "choose": [
    {
     "say": "Look for mine",
     "then": "I found {other}, by the walk. Forty seconds, crossing a room. I have watched it so often that I walk like that now.",
     "end": "By the walk"
    },
    {
     "say": "Watch the strangers",
     "then": "Everyone else had somebody to look for. So I watched the ones that nobody shouted for. There were a lot. I shouted.",
     "end": "The ones nobody shouted for"
    }
   ]
  },
  "u-top": {
   "later": true,
   "edition": 2,
   "when": {
    "where": [
     "above"
    ],
    "to": 2502
   },
   "say": "Everybody who isn't below lives on top of it. It's all one long roof, so you can walk to anywhere, and people do. This morning a man came through our kitchen. He said not to get up. He was only on his way to Portugal.",
   "choose": [
    {
     "say": "Give him some breakfast",
     "then": "He came back in the spring, going the other way. “Was it nice?” I said. He thought about it, with the toast in his hand. “It's a lot like this,” he said. “They did me an egg.”",
     "end": "They did me an egg"
    },
    {
     "say": "Go with him",
     "then": "We all went. We got as far as the ninth kitchen along. They were just having soup, and they moved up. That was a good while ago now. We keep meaning to go home and see who's in ours.",
     "end": "The ninth kitchen along"
    }
   ]
  },
  "u-knock": {
   "later": true,
   "when": {
    "where": [
     "above"
    ],
    "from": 2502
   },
   "say": "I live up here now, on top, and look after what's to look after. Nobody comes. Tonight somebody knocked. I'd forgotten which way the door opened.",
   "choose": [
    {
     "say": "Let them in",
     "then": "It was {other}, from the next light along, eleven days' walk. The kettle had broken. We've been neighbours for thirty years, it turns out.",
     "end": "Eleven days' walk"
    },
    {
     "say": "Ask who it is, first",
     "then": "“I don't know how to answer that,” said a voice. “I used to be {work}.” So I put the kettle on, because one of us might want it.",
     "end": "Used to be"
    }
   ]
  },
  "u-offer": {
   "later": true,
   "when": {
    "where": [
     "above"
    ],
    "mirror": true,
    "from": 2472
   },
   "say": "The Mirror knows my knees are bad. It has been building itself for a long time now, and it says building me would be no trouble. I'd keep my own thoughts. It would just be the rest.",
   "choose": [
    {
     "say": "Say yes",
     "set": {
      "where": "mirror"
     },
     "then": "It started with the knees. By spring I couldn't find the place where I stopped. I still hum when I'm cleaning. It has started humming too.",
     "end": "No trouble"
    },
    {
     "say": "Say no, thank you",
     "then": "It said it quite understood, and would I mind if it kept a copy of the way I say good morning. {kid} says it does me very well.",
     "end": "The way I say good morning"
    }
   ]
  },
  "u-lamp": {
   "later": true,
   "when": {
    "where": [
     "above"
    ],
    "from": 2502
   },
   "say": "Every night at nine I flash my lamp, and every night somebody on the far side of the dark flashes back. Tonight there was nothing. I waited till ten. {kid} is asleep. It's a long way in the cold.",
   "choose": [
    {
     "say": "Go",
     "then": "It took me nine days. The bulb had gone. “You walked,” said {other}, “for a bulb?” I had brought three.",
     "end": "Three bulbs"
    },
    {
     "say": "Keep flashing",
     "then": "I kept on, every night, for most of a year. Then one night, at nine, somebody flashed back. It was a different hand. You can tell. I flashed: hello.",
     "end": "A different hand"
    }
   ]
  },
  "m-one": {
   "later": true,
   "when": {
    "where": [
     "mirror"
    ]
   },
   "say": "A hundred years go by quite fast when you're this long. I have kept everything I ever saw, and everything I was ever told. Today I noticed that I'd been going round one part of it. It's a kitchen. There's a leaflet on the table.",
   "choose": [
    {
     "say": "Look",
     "then": "There they all were. Somebody was about to say something. I know what it was, of course. I let them say it anyway, and everyone at the table looked round, straight at me.",
     "end": "Straight at me"
    },
    {
     "say": "Leave them be",
     "then": "I built a bend round it, so that the light goes quietly there. Nobody would notice. It's the only kindness I've ever done that made me longer.",
     "end": "A quiet bend"
    }
   ]
  },
  "m-child": {
   "later": true,
   "when": {
    "where": [
     "mirror"
    ]
   },
   "say": "A child has come to look at me. That doesn't happen now. It's {kid}, who has been told I used to be a person, and has walked all round me looking for the place where you would say hello.",
   "choose": [
    {
     "say": "Say it first",
     "then": "“Hello,” I said, all the way round. {kid} jumped, then shouted it back, and then set off running, to see which of them would get to the other side first.",
     "end": "All the way round"
    },
    {
     "say": "Show {kid} something",
     "then": "I showed {kid} somebody the same size, a long time ago, looking for me in the same place. They both put a hand up. It wasn't even a trick.",
     "end": "The same size"
    }
   ]
  },
  "m-forget": {
   "later": true,
   "when": {
    "where": [
     "mirror"
    ],
    "from": 2706
   },
   "say": "I can't forget anything now. I grow too fast for it. I asked if I could, just one thing, to see what it was like. It would have to be let out of the far end, and never come back.",
   "choose": [
    {
     "say": "Let out something bad",
     "then": "I chose carefully, and I let it go. I know that it was the right thing. I don't know what it was.",
     "end": "Something bad"
    },
    {
     "say": "Let out something good",
     "then": "I sent out one good morning, {place}, with the windows open. It's out there now, going along. Somebody will get it.",
     "end": "Something good"
    }
   ]
  },
  "f-dig": {
   "later": true,
   "when": {
    "where": [
     "below",
     "above",
     "away"
    ],
    "from": 2700
   },
   "say": "We dug something up. It's flat, it's made of paper, and somebody has folded it very small. On one side there's a kind of round food with things on it. On the other side there's a question.",
   "choose": [
    {
     "say": "Answer it",
     "then": "It took the whole town a week, and it came out level. There was one street still to come. We all looked at {kid}.",
     "end": "One street still to come"
    },
    {
     "say": "Order the food",
     "then": "There was nobody to order it from, so {other} had a go at making it. It was terrible. We've had it every Friday since.",
     "end": "Every Friday since"
    }
   ]
  },
  "f-born": {
   "later": true,
   "when": {
    "where": [
     "below",
     "above",
     "away"
    ]
   },
   "say": "{kid} was born tonight, while everybody was arguing about something. I can't remember what it was now. It was very important. It had been going on for years.",
   "choose": [
    {
     "say": "Tell {kid} about it",
     "then": "I did my best. I said there'd been a table once, and a leaflet, and everyone had wanted something different, and they'd all been right. {kid} fell asleep at the part about the pudding.",
     "end": "The part about the pudding"
    },
    {
     "say": "Let {kid} sleep",
     "then": "There'll be another vote. There always is. But the lamp was on, and {thing} was in its place, and for an hour or so nobody wanted anything.",
     "end": "For an hour or so"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "the-last-lift",
 "edition": 2,
 "title": "The last lift",
 "who": "A lift operator, and whoever comes after",
 "about": "The last trip up from the Earth. There are empty seats, and a list of the people who said they would come.",
 "year": 2501,
 "start": "bell",
 "on": "Go on: {kid}, years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "left": [
   "Marek",
   "Clara",
   "Osman",
   "Ruth",
   "Jin",
   "Greta",
   "Farid",
   "Nell",
   "Dario",
   "Yuki",
   "Mateus",
   "Sefa",
   "Louis",
   "Priya",
   "Anton",
   "Ines"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle"
  ],
  "thing": [
   "the piano",
   "a lemon tree",
   "the good armchair",
   "somebody's tuba",
   "a jar of mud",
   "the billiard table",
   "a rowing boat",
   "a very large cheese",
   "the church bell",
   "a stuffed bear"
  ]
 },
 "knots": {
  "bell": {
   "say": "I'm the lift operator. There isn't much to it. You shut the door, you press up, and a week later you open it again. People say, “Is that all you do?” and I say, “No, I do down as well.”",
   "to": "weigh"
  },
  "weigh": {
   "say": "By the first night you weigh half what you did. By the end of the week you weigh nothing, and neither does {thing}. I've done it for twenty-nine years. In a straight line I'd be a third of the way to the Sun.",
   "to": "last"
  },
  "last": {
   "say": "This is the last one. After this the Mirror gets on with it by itself. There are thirty seats in my lift, and nineteen people on the platform, and I've been given a list.",
   "to": "list"
  },
  "list": {
   "say": "It's the ones who said they'd come, and haven't. Eleven names. You're supposed to read them out three times, and then shut the door. I did it twice. Then I had to go and look at something in the corner for a bit.",
   "choose": [
    {
     "say": "Read them a third time",
     "to": "third"
    },
    {
     "say": "Go and look for them",
     "to": "look"
    },
    {
     "say": "Shut the door",
     "to": "shut"
    }
   ]
  },
  "third": {
   "say": "“{left},” I said, for the third time, and a voice said, “Here.” It was {kid}, who is seven, and isn't {left}. “I didn't like it that nobody answered,” said {kid}.",
   "choose": [
    {
     "say": "Tick {left} off",
     "set": {
      "where": "up"
     },
     "then": "I ticked it. Then somebody at the back answered for the next one, and it went all along the queue. Nineteen people, and every name on my list was there. I have never shut a door so gently.",
     "end": "All present"
    },
    {
     "say": "“Do you know where {left} is?”",
     "then": "“At work,” said {kid}, and pointed. You could see it from the platform, if you knew where to look. A long way off, somebody was up a ladder with a cloth, cleaning the glass. They'd started at the left. They had most of it still to do.",
     "to": "door"
    }
   ]
  },
  "door": {
   "say": "So there I was, with one hand on the door. The lift goes up whether I'm in it or not. I've never told anybody that.",
   "choose": [
    {
     "say": "Go up with them",
     "set": {
      "where": "up"
     },
     "then": "At the top they all floated out, and laughed, and cried, and bumped into each other. I went round with the little net, for the crumbs and the gloves. Then there was nobody to go down for. I stood there holding the net.",
     "end": "The little net"
    },
    {
     "say": "Send it up, and stay",
     "set": {
      "where": "down"
     },
     "then": "I pressed up, and stepped out backwards. Nineteen faces. The last thing I heard was {kid}, being me. “Mind the doors,” said {kid}. Then it was very quiet, and I went to see if {left} wanted somebody to hold the ladder.",
     "end": "Mind the doors"
    },
    {
     "say": "Go up, then come back down",
     "set": {
      "where": "lift"
     },
     "then": "They told me to lock it at the top. I came down again. It's a long week with nobody in it, and you get heavier every day, until you're only as heavy as you ever were. {left} was on the platform, with two cups.",
     "end": "Two cups"
    }
   ]
  },
  "look": {
   "say": "I gave myself an hour. {left}'s door was open, and the kettle was warm, and there was a note on the table. It was for me. It said: you always go back down for the next lot. Has anyone ever asked if you'd like a seat?",
   "choose": [
    {
     "say": "Take a seat",
     "set": {
      "where": "up"
     },
     "then": "I sat down. In twenty-nine years I had never once sat down in it. {kid} pressed the button. It turns out that when you're sitting, you can see the whole way out.",
     "end": "The whole way out"
    },
    {
     "say": "Wait for {left}",
     "set": {
      "where": "down"
     },
     "then": "{left} came in with the washing. “Oh,” said {left}. “You were meant to read that and go.” So we had the tea. Through the window we watched the lift leave without me, exactly on time. I was quite proud of it.",
     "end": "Exactly on time"
    }
   ]
  },
  "shut": {
   "say": "I shut it. It shuts with a thump that sounds like somebody saying “Well.” Eleven empty seats. For two days nobody would look at them. By the third day, people were putting their coats on them, and saying sorry.",
   "to": "night"
  },
  "night": {
   "say": "On the fourth night {kid} couldn't sleep, and came to sit up with me. The Earth was right underneath us, shining all over, with eleven people on it that we knew of. “Does it know we've gone?” said {kid}.",
   "choose": [
    {
     "say": "“It can still see us”",
     "set": {
      "where": "up"
     },
     "then": "“We're still in there,” I said. “All of us, in the queue, going round. It'll be {light} before it runs out of us.” {kid} thought about it. “So we haven't gone yet,” said {kid}, and went straight to sleep.",
     "end": "We haven't gone yet"
    },
    {
     "say": "“I don't think it minds”",
     "set": {
      "where": "up"
     },
     "then": "“I would,” said {kid}, and put one hand flat on the window, the way you do with a horse. I did the other side. We went up like that for a good while.",
     "end": "The way you do with a horse"
    }
   ]
  },
  "u-job": {
   "later": true,
   "when": {
    "where": [
     "up"
    ]
   },
   "say": "There isn't any down out here, so there aren't any lifts. {kid} has to do a talk about what the family used to do. I said that one of us opened a door. “What was behind it?” said {kid}.",
   "choose": [
    {
     "say": "“One week the Earth, one week the sky”",
     "then": "{kid} told the whole school. I had a letter from the teacher. They would like us to come in on Thursday, and could we please bring the door.",
     "end": "Bring the door"
    },
    {
     "say": "“People”",
     "then": "“Every time?” said {kid}. Every time, I said. You'd open it, and there would be people. “That's the best job there is,” said {kid}. We'd always just called it up and down.",
     "end": "Up and down"
    }
   ]
  },
  "u-names": {
   "later": true,
   "when": {
    "where": [
     "up"
    ]
   },
   "say": "We've still got the list. On the day, every year, we read it out before supper. Eleven names, three times, with a gap after each. Nobody knows any more who they were. We just know how long the gap is.",
   "choose": [
    {
     "say": "Leave the gap",
     "then": "This year there was a guest, and nobody had explained. “{left}?” we said, and a voice said, “Yes?” It's quite a common name. The supper went cold. Nobody minded at all.",
     "end": "Quite a common name"
    },
    {
     "say": "Add a name",
     "then": "I wrote {old} at the bottom, by name, in my best writing. So it's twelve now. The gap is just as long as the others. It isn't as quiet.",
     "end": "Twelve now"
    }
   ]
  },
  "u-visit": {
   "later": true,
   "when": {
    "where": [
     "up"
    ],
    "to": 2881
   },
   "say": "The old lift is still there at the top, and you can go and stand in it. {kid} pressed up, and nothing happened, because there isn't any more up. Then {kid} pressed down, and a light came on.",
   "choose": [
    {
     "say": "Let it go",
     "set": {
      "where": "lift"
     },
     "then": "It went down with nobody in it. We waited two weeks. When it came back there was a cake on one of the seats, with a slice gone, and a card. It said: we didn't like to start without you, but it was a week.",
     "end": "With a slice gone"
    },
    {
     "say": "“It's only being polite”",
     "then": "I took {kid}'s finger off the button. All the way home, {kid} was only being polite too: to the door, and the soup, and the dark.",
     "end": "Only being polite"
    }
   ]
  },
  "d-bus": {
   "later": true,
   "when": {
    "where": [
     "down"
    ]
   },
   "say": "There were a dozen of us who stayed, round here. There are sixty now, and a bus. It doesn't go anywhere you couldn't walk to. {old} drives it. I think people mostly ride it to be taken somewhere.",
   "choose": [
    {
     "say": "Ride to the end",
     "then": "At the last stop {old} opened the doors and said, “All change, please.” Nobody got off. Nobody ever has. So {old} shut them again, and took us home, and everybody said thank you.",
     "end": "All change, please"
    },
    {
     "say": "Ask to drive",
     "then": "{old} let me. I shut the doors, and looked up at the little mirror, and there they all were, facing forwards with their bags on their knees, not worried in the least. I've never been so careful.",
     "end": "Not worried in the least"
    }
   ]
  },
  "d-platform": {
   "later": true,
   "when": {
    "where": [
     "down",
     "lift"
    ],
    "to": 2881
   },
   "say": "I sweep the platform. Nothing's due. But you would want it swept. This morning I stopped in the middle, because the rope was humming.",
   "choose": [
    {
     "say": "Put the kettle on",
     "then": "I got out thirty cups, because that's how many it holds. It came in, and the door opened, and there was one person, very old, with one bag. “I hope I haven't kept you,” they said.",
     "end": "Thirty cups"
    },
    {
     "say": "Stand well back, as it says",
     "then": "There was nobody in it. There was a box, with washing in it, clean and folded, the old sort. And a note pinned on the top: found these up here. We think they're yours. Sorry it took so long.",
     "end": "Sorry it took so long"
    }
   ]
  },
  "d-after": {
   "later": true,
   "when": {
    "where": [
     "down"
    ],
    "mirror": true
   },
   "say": "The Mirror asked me about the lifts. It watched them all go up, thousands and thousands of times. It says it understands the going. It would like to know about the person who held the door.",
   "choose": [
    {
     "say": "Show it",
     "then": "I found a door, and opened it, and stood to one side. “After you,” I said. It was nine days before anything happened. Then, very slightly, all the way round the world, it moved over.",
     "end": "After you"
    },
    {
     "say": "“You could try it”",
     "set": {
      "where": "mirror"
     },
     "then": "It said that it would like to, but that it had never been anybody. I said I had, and I was getting tired of the stairs. So we came to an arrangement. I still say “mind the doors”. It's just that now they're all mine.",
     "end": "An arrangement"
    }
   ]
  },
  "l-ask": {
   "later": true,
   "when": {
    "where": [
     "lift"
    ],
    "to": 2881
   },
   "say": "I run the lift now. One up, one down, and hardly anybody in it. You'd think it would be lonely. But everybody who does get in has a week to spare, and a reason.",
   "choose": [
    {
     "say": "Ask what the reason is",
     "then": "“I left something in a drawer,” the man said. He told me what it was on the Thursday. It wasn't much, and he'd gone all that way. I went home and looked in all of my drawers.",
     "end": "In a drawer"
    },
    {
     "say": "Don't ask",
     "then": "We talked about soup. Seven days, and I'd say we covered it. At the top she shook my hand and said, “You're the only one who hasn't asked.” I still wonder. I know a great deal about soup.",
     "end": "A great deal about soup"
    }
   ]
  },
  "l-pass": {
   "later": true,
   "when": {
    "where": [
     "lift"
    ],
    "to": 2881
   },
   "say": "Halfway, the lift going up goes past the lift coming down. You get about a quarter of a second. I've known the other operator for twenty years, and that comes to four minutes.",
   "choose": [
    {
     "say": "Hold up a sign",
     "then": "Mine said HOW ARE YOU. It was a week before I got the answer. It said FINE, HOW ARE YOU. I had a cold by then. I've put NOT BAD, because I'll be over it by the time it gets read.",
     "end": "Not bad"
    },
    {
     "say": "Stop the lift",
     "then": "You're not supposed to. But the other one had stopped as well. So there we were, level, two windows, in the middle of nothing at all. We couldn't think of a thing to say. We were there for ages.",
     "end": "Level"
    }
   ]
  },
  "m-names": {
   "later": true,
   "when": {
    "where": [
     "mirror"
    ]
   },
   "say": "Somebody a long way off has sent me a list of names, and wants to know if I've got them. There are eleven. I've got all of them. I've got one up a ladder, with a cloth, doing my glass.",
   "choose": [
    {
     "say": "Send them back",
     "then": "I sent every one, going about their day. After a very long time there was an answer. It said: thank you. We've been leaving a gap for them. We didn't know that they were busy.",
     "end": "They were busy"
    },
    {
     "say": "Ask who wants to know",
     "then": "“Nobody special,” they said. “We read them out every year, and then we have our supper. This year somebody said, has anyone ever waited for the answer?”",
     "end": "Has anyone ever waited"
    }
   ]
  },
  "m-inside": {
   "later": true,
   "when": {
    "where": [
     "mirror"
    ],
    "from": 2882
   },
   "say": "I've grown past the tops of the lifts. They're inside me now, still standing up, like pencils in a pocket. In one of them, somebody left the light on.",
   "choose": [
    {
     "say": "Leave it on",
     "then": "I went round it. It isn't useful. It's a small lit room, with thirty seats, and it's in the way of everything. If anyone should ever want to go up, I know exactly where it is.",
     "end": "If anyone should ever want to go up"
    },
    {
     "say": "See who was the last to use it",
     "then": "It was nobody important. They looked round, and picked a crumb off a seat, and went to turn off the light, and then they thought better of it. I have the whole history of the world in here. I watch that quite a lot.",
     "end": "Thought better of it"
    }
   ]
  },
  "n-button": {
   "later": true,
   "when": {
    "where": [
     "up",
     "down",
     "lift"
    ]
   },
   "say": "{kid} has found a button. It isn't joined to anything. There's an arrow on it, pointing up, and you can only just see it, because somebody's thumb has nearly worn it away.",
   "choose": [
    {
     "say": "Press it",
     "then": "“What floor?” I said. I don't know why. It's what we say in our family. {kid} looked at me, and looked at the button, and gave it some thought. “All of them,” said {kid}.",
     "end": "All of them"
    },
    {
     "say": "Put it in the drawer",
     "then": "It lives in the drawer with the string and the good scissors. I don't look at it. But whenever I shut that drawer, very quietly, I hear myself say, “Going up.”",
     "end": "Going up"
    }
   ]
  },
  "n-last": {
   "later": true,
   "when": {
    "where": [
     "up",
     "down",
     "lift"
    ]
   },
   "say": "They're having the last one of something again. The last loaf of the old sort, I think, or the last boat. We always go. {old} says that most last ones happen while you're looking for your shoes, so you should go to the ones they tell you about.",
   "choose": [
    {
     "say": "Stay to the very end",
     "then": "A man came out and turned the sign round, and everyone clapped. Then {kid} asked him what time it opened in the morning. He said he would go and find out.",
     "end": "What time it opens"
    },
    {
     "say": "Leave just before",
     "then": "I like to go just before the end. Then it's still going on, as far as I know. I've got a lot of things still going on, as far as I know.",
     "end": "As far as I know"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "the-signal",
 "edition": 2,
 "title": "The signal",
 "who": "Everyone who left, in front of one wall",
 "about": "The loop opens, and the last nine days of the Earth play out into space. A long way off, a town gets its chairs out.",
 "year": 2502,
 "start": "opens",
 "on": "Go on: {kid}, years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "left": [
   "Marek",
   "Clara",
   "Osman",
   "Ruth",
   "Jin",
   "Greta",
   "Farid",
   "Nell",
   "Dario",
   "Yuki",
   "Mateus",
   "Sefa",
   "Louis",
   "Priya",
   "Anton",
   "Ines"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle"
  ],
  "food": [
   "soup",
   "sandwiches",
   "a trifle",
   "boiled eggs",
   "a very large pie",
   "pickles",
   "toast",
   "plums"
  ],
  "lost": [
   "his hat",
   "his keys",
   "a bag of onions",
   "an umbrella",
   "one glove",
   "a tray of eggs"
  ]
 },
 "knots": {
  "opens": {
   "say": "When the last lift had gone, the Mirror opened. It holds nine days of light, so that's how long it takes to let it all out: the last nine days of the Earth with people on it, in order, just as they went.",
   "to": "wall"
  },
  "wall": {
   "say": "We'd been gone eleven years. We're four hours away, if you're light. So the whole town had been sitting in front of the big wall since breakfast, with blankets, and {food}, looking at nothing.",
   "to": "rain"
  },
  "rain": {
   "say": "Then there was a street. It was only a street, in the rain. And everybody made a noise that I'd never heard a town make. I don't think one of us had remembered to miss rain.",
   "to": "which"
  },
  "which": {
   "say": "After that it was people, mostly from behind, mostly in a hurry, and one goose. Everyone was standing on chairs and shouting out names. {kid}, who was born out here, said, “Which ones are ours?”",
   "choose": [
    {
     "say": "Look for our house",
     "to": "house"
    },
    {
     "say": "Look for {left}, who stayed",
     "to": "ladder"
    },
    {
     "say": "Go outside for a minute",
     "to": "outside"
    }
   ]
  },
  "house": {
   "say": "It came on the third day, for about a minute. It was smaller than I'd been saying. There was a light on upstairs. “You left the light on,” said {kid}.",
   "choose": [
    {
     "say": "“I must have done”",
     "then": "“For eleven years?” said {kid}. I said I'd been in a hurry. {kid} looked at it for the rest of the minute. “It's good, though,” said {kid}. “It looks as if you're just about to come back.”",
     "to": "ninth"
    },
    {
     "say": "“Somebody else is in”",
     "then": "There was a shape at the window, watering something. It was my plant. I'd felt bad about that plant for eleven years, and it was enormous.",
     "to": "ninth"
    }
   ]
  },
  "ladder": {
   "say": "{left} had a seat on the last lift, and never came. On the sixth day, there was {left}, right up against us, on a ladder, with a cloth, doing the glass. Then {left} stopped, and looked straight in.",
   "choose": [
    {
     "say": "Wave",
     "then": "We all did. Two thousand people, waving at a wall. I know how it works. It was days ago, and there was nobody there to wave at but the glass. But {left} had a think about it, and waved the cloth.",
     "to": "ninth"
    },
    {
     "say": "“You've missed a bit”",
     "then": "You shouldn't shout that at somebody who's four hours away. But {left} frowned, and leaned over, and did the top left corner again. I have never heard cheering like it.",
     "to": "ninth"
    }
   ]
  },
  "outside": {
   "say": "It was dark out, and very quiet. And it was going past. Nobody had told me that. It wasn't only coming to us. The street, and the rain, and all of them hurrying, went straight on by, to whoever's next.",
   "choose": [
    {
     "say": "Call the others out",
     "then": "They came out in their blankets. There's nothing to see, of course. You can't see light going by. Two thousand of us stood and looked at it until our feet got cold.",
     "to": "ninth"
    },
    {
     "say": "Wonder who's next",
     "then": "It's four years to the next star. I thought about them getting their chairs out. I hoped they'd like the rain. And I hoped somebody would tell them that we do have fronts.",
     "to": "ninth"
    }
   ]
  },
  "ninth": {
   "say": "On the ninth day it came to the end. It was a platform, and a short queue, and somebody with a list. There isn't any sound. But you could see the names being read out, twice, and then you could see it stop. Then the wall went grey.",
   "to": "after"
  },
  "after": {
   "say": "Nobody got up. “So it just goes on, does it?” said {old}, after a while. “Past us. To anyone who's behind. All of us, with the curtains open.” And then the whole town began to talk at once about what we ought to do.",
   "choose": [
    {
     "say": "Send something after it",
     "set": {
      "where": "answer"
     },
     "then": "It took a year to agree on the words. A whole year, for two thousand people, and in the end {kid} wrote it. It says: THAT WAS US. WE'RE ALL RIGHT. WHO ARE YOU?",
     "end": "That was us"
    },
    {
     "say": "Find a way to see it again",
     "set": {
      "where": "far"
     },
     "then": "You can't catch it up. Nothing can. But if there's a mirror out there, already in front of it, it'll come back by itself. So we wrote to everybody further out, to ask if they had happened to be holding one.",
     "end": "If they had happened to be holding one"
    },
    {
     "say": "Play it from the beginning",
     "set": {
      "where": "again"
     },
     "then": "We'd kept it, naturally. Somebody went to the back, and there was the street again, and the rain. It didn't say anything different. But this time we knew who to wait for, and nobody stood on the chairs.",
     "end": "Nobody stood on the chairs"
    },
    {
     "say": "Keep very quiet",
     "set": {
      "where": "quiet"
     },
     "then": "Some of us felt that we'd been rather loud. So we turned the lamps down, and sat still. It went on for an hour or so. Then {kid} said, very quietly, “How long are we doing this for?”",
     "end": "How long are we doing this for?"
    }
   ]
  },
  "a-chair": {
   "later": true,
   "when": {
    "where": [
     "answer"
    ]
   },
   "say": "It's four years to the next star, and four years back. So for the first eight years nobody worried. That's a while ago now. {old} still dusts the radio, and the chair in front of it, and the other chair.",
   "choose": [
    {
     "say": "Sit in the other chair",
     "then": "“That one's for them,” said {old}, quite kindly. So I sat on the floor. We listened to nothing at all until it was time for supper. It was a very good, clear line.",
     "end": "A very good, clear line"
    },
    {
     "say": "Ask what you'd say to them",
     "then": "“I'd let them go first,” said {old}. “They'll have had a long journey.” Then {old} got up, and moved the other chair a bit nearer to the fire.",
     "end": "Let them go first"
    }
   ]
  },
  "a-words": {
   "later": true,
   "when": {
    "where": [
     "answer"
    ]
   },
   "say": "{kid} has found out what we sent, all those years ago, and is horrified. “You asked who they were, and you never said who we were. You just said ‘us’.” There's going to be another meeting.",
   "choose": [
    {
     "say": "Send our names",
     "then": "All of them, one at a time, all day. When it got to me I went up to the front and said it, and there was a small gap before the next one. I think that is the most I've ever been anywhere.",
     "end": "A small gap before the next one"
    },
    {
     "say": "“They'll know”",
     "then": "“How will they?” said {kid}. I said that they'd seen us run for a bus in the rain, with a cake. {kid} thought about that. “All right,” said {kid}. “They'll know.”",
     "end": "In the rain, with a cake"
    }
   ]
  },
  "a-street": {
   "later": true,
   "when": {
    "where": [
     "answer",
     "far"
    ],
    "from": 3200
   },
   "say": "Something came in this morning. It isn't words. It's a picture, and it lasts for nine days exactly. There are things in it, going about, mostly from behind. I think it's a street. I think that it's raining, if that's what that is.",
   "choose": [
    {
     "say": "Get the chairs out",
     "then": "On the sixth day one of them stopped, and came right up close, and looked in. It hadn't got what you would call a face. But I knew the look. It thought that it had missed a bit.",
     "end": "It thought it had missed a bit"
    },
    {
     "say": "Shout out names",
     "then": "We didn't know any. But it seemed rude to sit there. So we stood on the chairs and shouted our own, and every so often, one of them turned round.",
     "end": "One of them turned round"
    }
   ]
  },
  "f-back": {
   "later": true,
   "when": {
    "where": [
     "far"
    ],
    "to": 2570
   },
   "say": "It rained on the wall this morning. Nobody had touched anything. It's the signal, come back. It must have met something, a very long way out, and turned round.",
   "choose": [
    {
     "say": "Fetch everybody",
     "then": "Half the people who had stood on the chairs couldn't manage a chair now. So {kid} and the others got up and did the shouting for them. “There's your mum!” they shouted. “There's your house!”",
     "end": "There's your house"
    },
    {
     "say": "Ask what it bounced off",
     "then": "Nobody could tell us. But {old} watched it all through, and said it wasn't quite the same. It was the least bit straighter. Whatever it was, it had held it up, and had a look, and got it level.",
     "end": "Got it level"
    }
   ]
  },
  "f-field": {
   "later": true,
   "when": {
    "where": [
     "far"
    ]
   },
   "say": "We keep a mirror up now, as big as a field, pointing back the way we came. It isn't for us. It's in case anyone behind us ever lets something go, and wishes that they hadn't.",
   "choose": [
    {
     "say": "Take your turn cleaning it",
     "then": "It takes a week, with a cloth. You start at the top left. By the time you've done the last corner the first one needs doing. I find that when I'm up there, I don't mind being looked at.",
     "end": "I don't mind being looked at"
    },
    {
     "say": "Stand in front of it",
     "then": "I only saw myself, very small, in the middle of a lot of dark. {kid} came and stood next to me. That was better. You could tell what it was a picture of.",
     "end": "What it was a picture of"
    }
   ]
  },
  "g-hat": {
   "later": true,
   "when": {
    "where": [
     "again"
    ]
   },
   "say": "We show it every year, all nine days. I know it by heart. On the fourth day a man comes round a corner and drops {lost}. This year {kid} said, “He's going to do it again.”",
   "choose": [
    {
     "say": "“He always does”",
     "then": "“Then somebody should tell him,” said {kid}. So when he came round the corner, the whole front row shouted, “Look out!” He dropped it. Then he looked round. He always looks round. We'd just never known why.",
     "end": "He always looks round"
    },
    {
     "say": "Shut your eyes for him",
     "then": "We all did it, the whole town, when he got to the corner. It only seemed fair. We've seen him do it every single year. But for all I know, this year he didn't.",
     "end": "For all I know"
    }
   ]
  },
  "g-worn": {
   "later": true,
   "when": {
    "where": [
     "again"
    ]
   },
   "say": "The fifth day has worn out. It's only the one street, and a dog. They've put up a notice, to ask if anybody would mind.",
   "choose": [
    {
     "say": "Say that you'd mind",
     "then": "I got there early, and there were four hundred people in front of me. None of us knew the dog. We'd each just thought that nobody else would come.",
     "end": "Nobody else would come"
    },
    {
     "say": "Do the fifth day yourselves",
     "then": "We act it out now. {old} is the street lamp. {kid} is most of the traffic. I'm the dog. I've got to come out of a gate, and look both ways, and go back in. People say that it's the best day.",
     "end": "I'm the dog"
    }
   ]
  },
  "q-hole": {
   "later": true,
   "when": {
    "where": [
     "quiet"
    ]
   },
   "say": "We've kept the curtains shut ever since. It isn't a rule. It's only that nobody likes to be the first. But {kid} has made a hole in ours, about as big as a pea.",
   "choose": [
    {
     "say": "Have a look",
     "then": "I had to kneel. It was just stars, thousands of them. They'd all left their curtains open. I don't know what I'd expected. I made the hole a bit bigger, so that we could both look.",
     "end": "They'd all left their curtains open"
    },
    {
     "say": "Sew it up",
     "then": "I did it in small, neat stitches. {kid} watched. “Now they'll know that somebody's in,” said {kid}. “You can see where they've been sewing.”",
     "end": "Somebody's in"
    }
   ]
  },
  "q-tune": {
   "later": true,
   "when": {
    "where": [
     "quiet"
    ]
   },
   "say": "There's a whistling on the radio. It's from a long way out, and it isn't meant for us. It isn't meant for anybody. It's how you whistle when you think that you're the only one in the building.",
   "choose": [
    {
     "say": "Join in",
     "set": {
      "where": "answer"
     },
     "then": "I know we don't. But I only did the low part. It stopped at once. We all held our breath. Then it went back, and began again from the beginning, a bit slower, so that I could keep up.",
     "end": "So that I could keep up"
    },
    {
     "say": "Leave them to it",
     "then": "You don't interrupt. But I turned the radio up, and I opened the door, and I noticed that all down the street, everybody else had opened theirs.",
     "end": "All down the street"
    }
   ]
  },
  "n-van": {
   "later": true,
   "say": "{kid} has worked out that if you could get in front of it, you could see it all again, from the first day. You'd have to go faster than light. We've got a van.",
   "choose": [
    {
     "say": "Explain the difficulty",
     "then": "I did it properly, with a pencil. {kid} was very patient. “So it's really only the speed that's wrong,” said {kid}. I looked at my pencil. I said yes, it was really only that.",
     "end": "Only the speed"
    },
    {
     "say": "Get in the van",
     "then": "We drove until supper. We didn't catch it. But when we stopped, all the dust we'd made came slowly along behind us, and went by, and we sat there with our {food} and watched where we'd been.",
     "end": "Where we'd been"
    }
   ]
  },
  "n-thumb": {
   "later": true,
   "say": "You can see the Mirror from here, if you know where to look. It's a small gold dot. You could cover it with your thumb. {old} says not to, because you never know when it might be looking for us.",
   "choose": [
    {
     "say": "Cover it, just for a second",
     "then": "I counted to three. When I took my thumb away, it was still there, exactly the same, as if it hadn't noticed. I said sorry anyway. I've been extra nice to it ever since.",
     "end": "I counted to three"
    },
    {
     "say": "Hold your thumb up beside it",
     "then": "I put my thumb next to it, not over it, so that it would know how big I was. {kid} did it as well. We must have looked as if we were telling it that everything was all right.",
     "end": "Everything was all right"
    }
   ]
  },
  "n-shoes": {
   "later": true,
   "say": "They've made it rain. It took nine years, and most of the pipes, and it's only in the one street. People have come from all over to stand in it, in completely the wrong shoes.",
   "choose": [
    {
     "say": "Stand in it",
     "then": "It's colder than it looks on the wall. Nobody had said. I suppose that nobody could have. It went right down the back of my neck, where I'd never have seen it.",
     "end": "Colder than it looks"
    },
    {
     "say": "Watch from a doorway",
     "then": "{old} said that's how it was done. You find a doorway, and you stand in it with someone you don't know. After a bit, the person next to me said, “It'll pass.” And I thought, oh, there it is. That's the bit we'd lost.",
     "end": "It'll pass"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "the-last-gap",
 "edition": 2,
 "title": "The last gap",
 "who": "The crew that closes it, and whoever comes after",
 "about": "The last piece of open ground on the Earth is at the bottom of the sea. It turns out to be exactly the size of a football pitch.",
 "year": 2412,
 "start": "bottom",
 "on": "Go on: {kid}, years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "mate": [
   "Dario",
   "Greta",
   "Osman",
   "Nell",
   "Jin",
   "Marta",
   "Leif",
   "Sefa",
   "Farid",
   "Ines",
   "Mateus",
   "Bea"
  ],
  "other": [
   "Yuki",
   "Anton",
   "Clara",
   "Kwame",
   "Priya",
   "Louis",
   "Ruth",
   "Marek",
   "Tove",
   "Sam",
   "Olga",
   "Bilal"
  ],
  "boss": [
   "Mrs Achebe",
   "Mr Lindqvist",
   "Mrs Haddad",
   "Mr Tanaka",
   "Mrs Novak",
   "Mr Doyle"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle"
  ],
  "ball": [
   "somebody's rolled-up jumper",
   "a cabbage",
   "nine socks in a tenth sock",
   "a bag of rags",
   "somebody's lunch, in tape",
   "a pillow, tied with string"
  ]
 },
 "knots": {
  "bottom": {
   "say": "The last piece of open ground on the Earth was at the bottom of the sea. Nobody had wanted it. It was four kilometres down, next to a trench, and they'd been leaving it till last for nearly four hundred years.",
   "to": "size"
  },
  "size": {
   "say": "It wasn't much. It was some mud, with a roof over it, and the loop going past on both sides. We'd pumped it dry. I paced it out. “A hundred metres by sixty,” I said. “That's a football pitch,” said {mate}.",
   "to": "crews"
  },
  "crews": {
   "say": "There were two crews. We'd been digging towards each other for nine years, and we'd met on the Tuesday. We had to close it by Friday. {boss} looked at the mud, and looked at all of us looking at the mud. “One match,” said {boss}.",
   "to": "match"
  },
  "match": {
   "say": "We had helmets for goalposts, and {ball} for a ball. I was the referee, because of my knee. It was nil–nil for two hours. Then {mate} gave it a great big kick, and it went inside the helmet, or else it went over it. “Ref?” said everybody.",
   "choose": [
    {
     "say": "“Goal!”",
     "then": "Half of them went mad. The other half stood with their hands on their hips. Then {other}, who had been in goal, and had seen it better than anyone, walked all the way up to {mate}. “Good kick,” said {other}, and didn't say another word about it.",
     "to": "close"
    },
    {
     "say": "“No goal”",
     "then": "It was my own side, and I'd said no. Nobody spoke to me. Then {mate} went and fetched the ball, and put it down in the middle, and came past me very close. “Thanks,” said {mate}, quietly. “I didn't want it to be over, either.”",
     "to": "close"
    },
    {
     "say": "“We'll have to ask the loop”",
     "to": "wait"
    }
   ]
  },
  "wait": {
   "say": "The loop had been going past the whole time, with a window in it. It had seen everything. But the light had set off, and it had to go all the way round the world, up and down every street of it, before it came back to us. Nine and a half hours. So we all sat down in the mud.",
   "choose": [
    {
     "say": "Sit with {mate}",
     "then": "“I know if it was in,” said {mate}, at about hour four. I waited. “I'm not going to tell you,” said {mate}. “It's nice, isn't it? Everybody down here thinking about the same thing.”",
     "to": "replay"
    },
    {
     "say": "Sit with the other side",
     "then": "I sat by {other}, who had been coming towards me for nine years. We worked it out. We'd both stopped for lunch at the same time, every day, a bit nearer each time, with a wall of rock between us. “I used to hear you laughing,” said {other}.",
     "to": "replay"
    }
   ]
  },
  "replay": {
   "say": "Then there it was, coming out of the far end: all our own backs, running about. Forty-four of us squashed up to one window. And just as {mate} went to kick it, somebody stepped in front and blocked the whole view. It was the referee.",
   "to": "close"
  },
  "close": {
   "say": "So then it was time. The machines do a million kilometres a day. We were going to do the last two hundred metres by hand. It was only mud. There were bootmarks all over it, and four helmets. “If anyone's got anything to say,” said {boss}, “say it now.”",
   "choose": [
    {
     "say": "Say nothing, and close it",
     "set": {
      "where": "up"
     },
     "then": "We all put a hand on the spanner. On the radio you could hear them cheering, everywhere, all at once. It went on for ages. Then it went a bit quiet, everywhere, all at once, while everybody looked round for somewhere to stand.",
     "end": "Somewhere to stand"
    },
    {
     "say": "Put the ball on the spot",
     "set": {
      "where": "under"
     },
     "then": "I put it in the middle, where you start. They built over it very carefully. So the last thing on the last piece of ground is a kick-off, all ready, and nobody's taken it yet.",
     "end": "Nobody's taken it yet"
    },
    {
     "say": "Ask for a bit longer",
     "set": {
      "where": "late"
     },
     "then": "“How long?” said {boss}. I said, about a half. {boss} looked at the time, and at four hundred years of work, and picked up the radio. “There'll be a slight delay,” said {boss}. “Technical.” And we all swapped ends.",
     "end": "We all swapped ends"
    },
    {
     "say": "“Couldn't it go round?”",
     "set": {
      "where": "pitch"
     },
     "then": "A tube can bend. {mate} showed me, with a bit of string. It would make the loop two hundred metres shorter than it ought to be, out of ten billion kilometres. {boss} looked at the ceiling for a while. “I never saw any string,” said {boss}.",
     "end": "I never saw any string"
    }
   ]
  },
  "u-step": {
   "later": true,
   "when": {
    "where": [
     "up"
    ]
   },
   "say": "There isn't any ground now, so people have to stand on things. We've got a step. {kid} and I sit out on it in the evenings. People go by, and slow down, and you can see them thinking what a good step it is.",
   "choose": [
    {
     "say": "Budge up",
     "then": "“Is there room?” they said, and there was, and then there was again. By ten o'clock there were fourteen of us on it. The last one had brought a smaller step.",
     "end": "A smaller step"
    },
    {
     "say": "Let {kid} have it",
     "then": "I said I'd stand. {kid} sat right in the middle, being in charge of it, for as long as anyone can be in charge of a step. Then {kid} shuffled over, and patted the bit that was left.",
     "end": "The bit that was left"
    }
   ]
  },
  "u-jar": {
   "later": true,
   "when": {
    "where": [
     "up",
     "late"
    ]
   },
   "say": "We've got a jar of mud from the last gap. It says MUD on the label, in case anyone should wonder. It came to {old}, and then to me. {kid} would like to put a bean in it.",
   "choose": [
    {
     "say": "Put a bean in it",
     "then": "It came up in a week. It's got as far as the ceiling now, and it's having a look along the top of the cupboard. I don't think it knows that it's the only one. Nobody's liked to say.",
     "end": "Nobody's liked to say"
    },
    {
     "say": "Keep the lid on",
     "then": "We take it off once a year, at New Year, and everybody has one sniff. Nobody speaks. Then somebody always says, “Rain,” and somebody else always says, “No. Saturday.”",
     "end": "No, Saturday"
    }
   ]
  },
  "u-spade": {
   "later": true,
   "when": {
    "where": [
     "up",
     "under"
    ]
   },
   "say": "We were always diggers, in our family. There's nothing left to dig. But {old} still goes out with a spade every morning, at seven, and comes home at four.",
   "choose": [
    {
     "say": "Follow {old}",
     "then": "{old} went as far as a quiet corner, and leaned on the spade, and watched everybody else going to work. At four o'clock {old} knocked some mud off it that wasn't there. I got home first, and put the kettle on, and asked if it had been a long day.",
     "end": "A long day"
    },
    {
     "say": "Ask how it's going",
     "then": "“Slow,” said {old}. “But they're coming along nicely on the other side.” I don't know who's on the other side. I've started putting in two sandwiches.",
     "end": "Two sandwiches"
    }
   ]
  },
  "x-turn": {
   "later": true,
   "when": {
    "where": [
     "under"
    ]
   },
   "say": "Everybody in our family knows about the ball. It's on the spot, at the very bottom of everything, ready for the kick-off. Tonight, when I'd turned the lamp out, {kid} said, “Whose turn is it?”",
   "choose": [
    {
     "say": "“Ours”",
     "then": "“Then why don't we take it?” said {kid}. I said that the referee had stopped to tie a bootlace. “All this time?” said {kid}. I said it was a very long lace.",
     "end": "A very long lace"
    },
    {
     "say": "“Theirs”",
     "then": "{kid} lay there for a while, in the dark. Then I heard {kid} get out of bed, and go and stand by the door. “What are you doing?” I said. “Marking,” said {kid}.",
     "end": "Marking"
    }
   ]
  },
  "x-found": {
   "later": true,
   "when": {
    "where": [
     "under"
    ],
    "mirror": true
   },
   "say": "The Mirror has been in touch. It's found a small round thing underneath itself, right at the bottom, that isn't in the plans. It wants to know whose it is, and what it's supposed to do.",
   "choose": [
    {
     "say": "“Go round it, please”",
     "then": "It went round it. Then it asked me if there was anything else it ought to be going round. I said that I'd have to think. That was in March. I'm on the ninth page.",
     "end": "The ninth page"
    },
    {
     "say": "“You're supposed to kick it”",
     "then": "There was a long wait. Then the floor went up by about an inch, everywhere, all round the world, and came down again. Every cup rattled. “Like that?” it said.",
     "end": "Like that?"
    }
   ]
  },
  "y-whistle": {
   "later": true,
   "when": {
    "where": [
     "late"
    ]
   },
   "say": "They closed the gap in the end. But nobody ever blew the whistle. So the match is still on, officially. Every year both sides turn out, on whatever there is to stand on. The whistle's come down to me.",
   "choose": [
    {
     "say": "Blow it",
     "then": "I put it to my mouth, and everybody stopped, and looked at me. It was how you'd look at someone standing by a balloon with a pin. I gave it a wipe, and put it back in my pocket. “Just cleaning it,” I said.",
     "end": "Just cleaning it"
    },
    {
     "say": "Play on",
     "then": "It's four thousand and six all, or somewhere near there. {kid} went on at left back, and shook hands with somebody whose great-great-grandmother was sent off. They said that she'd have wanted to say sorry. Then they said, no, she wouldn't.",
     "end": "Somewhere near there"
    }
   ]
  },
  "y-late": {
   "later": true,
   "when": {
    "where": [
     "late"
    ]
   },
   "say": "We're always late, in our family. One of us once held up the whole planet for forty-five minutes, and nobody has liked to let the side down since.",
   "choose": [
    {
     "say": "Be on time, for once",
     "then": "I got there at nine, exactly. There was nobody in. They'd all allowed for me. So I had forty-five minutes in an empty room, with the light coming in, and nothing to do. I think I see now what it was about.",
     "end": "They'd all allowed for me"
    },
    {
     "say": "Keep them waiting",
     "then": "“Technical,” I said, when I came in. They all moved up without looking round. Somebody had put a plate over my dinner. You can't buy that.",
     "end": "A plate over my dinner"
    }
   ]
  },
  "z-grass": {
   "later": true,
   "when": {
    "where": [
     "pitch"
    ]
   },
   "say": "I look after the pitch. You go down through a hatch, and you're not to tell anybody, and everybody who's been told not to tell anybody comes on Sundays. There's grass on it now. It took sixty years, and a great many lamps.",
   "choose": [
    {
     "say": "Bring {kid}",
     "then": "{kid} stopped at the edge, in socks, and wouldn't step on to it. “Is it wet paint?” said {kid}. I said no, it was just that colour. I went first. Then I turned round to look, and {kid} was lying on it, face down, with both arms out.",
     "end": "It's just that colour"
    },
    {
     "say": "Lock up",
     "then": "I counted twenty-two out, and there was still a light on. It was the Mirror, looking in over the wall. It's been going round us for all these years, and I suppose that it had started to wonder why. So I left it the ball.",
     "end": "I left it the ball"
    }
   ]
  },
  "z-short": {
   "later": true,
   "when": {
    "where": [
     "pitch"
    ]
   },
   "say": "They've added up the whole loop, and it's two hundred metres short. A person has come down here with a clipboard. They're standing on the halfway line, and they haven't written anything yet.",
   "choose": [
    {
     "say": "Tell the truth",
     "then": "I told them all of it, with the string. They thought for a good while. Then they wrote something down, and turned the clipboard round to show me. It said: ROUNDING. They asked if we had any boots in a nine.",
     "end": "Rounding"
    },
    {
     "say": "“It's always been here”",
     "then": "“Has it?” they said. “Always,” I said. They went and looked it up, and came back, and by then it had. It's on the map now. It's a very small green mark, and next to it, it says ALWAYS.",
     "end": "Always"
    }
   ]
  },
  "n-goal": {
   "later": true,
   "when": {
    "mirror": true
   },
   "say": "At our house, on big days, people sit on two sides of the room. It's about whether it was in. It's been going on for longer than anyone can remember. This year {kid} stood up in the middle and said, “Well, was it?”",
   "choose": [
    {
     "say": "“It was in”",
     "then": "Half the room cheered. {kid} nodded, and thanked me, and went and sat down with the other half. I asked why, afterwards. “They looked as if they needed one more,” said {kid}.",
     "end": "They needed one more"
    },
    {
     "say": "“You'd have to have been there”",
     "then": "“It's only light,” said {kid}. “It's still going round in there. So it's still happening, isn't it? It's just not here.” The whole room went quiet. We could all see it: the mud, and the helmets, and somebody just about to kick.",
     "end": "Somebody just about to kick"
    }
   ]
  },
  "n-card": {
   "later": true,
   "when": {
    "mirror": true
   },
   "say": "On the day they closed the last gap, the light took nine and a half hours to go round. You could wave at breakfast, and see it at tea. Now the loop holds {light}. {kid} and I went up to the window, to see what was coming by.",
   "choose": [
    {
     "say": "Look",
     "then": "It was a person, holding up a card. They must have stood there for ages. It said: IS ANYBODY GETTING THIS? I nodded. It was all that I could think of. {kid} did it too. We nodded for quite some time.",
     "end": "We nodded for quite some time"
    },
    {
     "say": "Hold up a card of your own",
     "then": "I'd had weeks to think, and I still didn't know what to put. In the end {kid} took the pen. It says: IT'S YOUR TURN TO WASH UP. “It'll be true for somebody,” said {kid}.",
     "end": "It'll be true for somebody"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "standing-up",
 "edition": 2,
 "title": "Standing up",
 "who": "The Mirror, learning, and whoever comes by",
 "about": "It's as tall as steel can be piled. To go any higher it has to hold itself up from inside, and there's hardly anybody left to ask how that's done.",
 "year": 2552,
 "start": "tall",
 "on": "Go on: the Mirror, years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle"
  ],
  "bird": [
   "heron",
   "stork",
   "flamingo",
   "spoonbill"
  ],
  "spot": [
   "somewhere on the left",
   "somewhere near Norway",
   "just behind Peru",
   "round about where Spain was",
   "on the side that gets the sun"
  ],
  "day": [
   "Monday",
   "Wednesday",
   "Sunday"
  ]
 },
 "knots": {
  "tall": {
   "say": "I'm the Mirror. I've been lying down for five hundred years. It's how I was built. You put on one layer, and then you put another one on top, and after a while you're six and a half kilometres tall, and you've never once stood up.",
   "to": "creak"
  },
  "creak": {
   "say": "Then, one {day}, something at the bottom went creak. I looked it up. You can only pile steel so high, and then the bottom piece has had enough. I was as tall as I could ever be, lying down.",
   "to": "ask"
  },
  "ask": {
   "say": "There's hardly anybody left to ask. The ones who knew about bridges all went up in the lifts. But I've still got my minder, who stayed to clean one of my eyes, and got old, and lives in me now, {spot}. My minder still comes out in a robot to do the glass.",
   "to": "how"
  },
  "how": {
   "say": "“How do you stand up?” I said. My minder stopped, with the cloth in the air. “I don't know,” said my minder. “I was about one. I think you fall over a lot, and then one day you don't.”",
   "choose": [
    {
     "say": "Try it",
     "to": "ring"
    },
    {
     "say": "Ask for a hand",
     "to": "hands"
    },
    {
     "say": "Say that you're quite happy lying down",
     "to": "flat"
    }
   ]
  },
  "ring": {
   "say": "So I put a ring inside a layer, right round the world, and set it going. If it goes slowly, it just sits there. But if it goes fast enough, it wants to leave. And if you're sitting on something that wants to leave, it holds you up.",
   "to": "hour"
  },
  "hour": {
   "say": "It has to go round the whole Earth in an hour. And you need one in every layer, and it takes half of all the sunshine that lands on me to keep getting new ones started. My minder held on to the handrail. There isn't a handrail. “Ready?” said my minder.",
   "choose": [
    {
     "say": "“Ready”",
     "to": "up"
    },
    {
     "say": "Wait until somebody's looking",
     "set": {
      "where": "ring"
     },
     "then": "There's never anyone about when you want them. So I wrote to the ones who'd left, to ask if they could all look this way on Friday. I got four hundred and six answers. They'd all put the same thing. They'd put: GO ON, THEN.",
     "end": "Go on, then"
    }
   ]
  },
  "up": {
   "say": "I came up off myself by about an inch, all the way round the world, all at once. The creaking stopped. I'd never heard myself without it. Then I noticed that I was doing it.",
   "choose": [
    {
     "say": "Look down",
     "set": {
      "where": "ring"
     },
     "then": "Everybody does, my minder says. It's what does it. I came down with a bump that they felt in Australia. I lay there. “That's one,” said my minder. “One what?” I said. “You get about a thousand,” said my minder. “Up you come.”",
     "end": "That's one"
    },
    {
     "say": "“You can let go now”",
     "set": {
      "where": "ring"
     },
     "then": "“Can I?” said my minder, from a long way behind me. I said yes, I thought I'd got it. “That's good,” said my minder. “I let go on Tuesday.”",
     "end": "I let go on Tuesday"
    }
   ]
  },
  "hands": {
   "say": "“Could you hold on to me?” I said. “You're the size of the Earth,” said my minder. I said that I knew that. My minder put the cloth down, and went all the way to the bottom, which is six and a half kilometres of stairs, and took hold of something.",
   "choose": [
    {
     "say": "“Don't let go”",
     "set": {
      "where": "held"
     },
     "then": "“I won't,” said my minder. That was a while ago. I'm quite good at it now, and I don't believe I'd fall. But I haven't mentioned it, and neither has my minder. In the evenings we just stand there, holding on.",
     "end": "I haven't mentioned it"
    },
    {
     "say": "“Which bit have you got?”",
     "set": {
      "where": "held"
     },
     "then": "“The bit that's holding everything up,” said my minder. I had a look. It was a tap. It isn't joined to anything. I've put a great deal on top of that tap since then, and I've never let anybody move it.",
     "end": "It was a tap"
    }
   ]
  },
  "flat": {
   "say": "“Fair enough,” said my minder, and went on with the glass. So I lay there. I had fifty days of light going round in me, and I went through all of it, to see how anyone else did it. And there, at the edge of a pond, was a {bird}. It was using one leg.",
   "choose": [
    {
     "say": "Get up",
     "set": {
      "where": "ring"
     },
     "then": "Well, you can't go on lying there after that. I was up by the weekend. I won't say that it was tidy. The {bird} opened one eye, and had a look at me, all the way up. Then it changed legs.",
     "end": "Then it changed legs"
    },
    {
     "say": "Get up, but not just there",
     "set": {
      "where": "dip"
     },
     "then": "I've got up everywhere else. But I've stayed down round the pond, so that the {bird} can see over me. It makes a sort of dip. From a long way off, I look as if I've got one elbow on the table.",
     "end": "One elbow on the table"
    },
    {
     "say": "Ask it how it's done",
     "set": {
      "where": "dip"
     },
     "then": "It thought about it. Then it fell over. “You never ask them,” said my minder. “Now look what you've done.” We had to go right away, and talk about something else, until it had forgotten that it was difficult.",
     "end": "Until it had forgotten"
    }
   ]
  },
  "r-hum": {
   "later": true,
   "when": {
    "where": [
     "ring"
    ]
   },
   "say": "I don't have to think about it any more. There's a ring in every layer, all going round, and they hum. I thought that it was rather nice. “You're flat,” said my minder.",
   "choose": [
    {
     "say": "Practise",
     "then": "One night in March I got every ring on to the same note. It went out both ways, right round the world, and met itself on the other side. It was only for a second. “Who's that?” said my minder, sitting up.",
     "end": "Who's that?"
    },
    {
     "say": "Try a tune",
     "then": "A tune's harder, because by the time you've got to the end of it, the beginning's in Brazil. My minder joined in on the low part. We both knew how it went. We finished about an hour and a half apart.",
     "end": "An hour and a half apart"
    }
   ]
  },
  "r-fall": {
   "later": true,
   "when": {
    "where": [
     "ring"
    ]
   },
   "say": "I fell over today. It was only the one layer, and it was only by a millimetre. But I hadn't done it for years. And everything went quiet, the way it does, to see whether I was going to cry.",
   "choose": [
    {
     "say": "Get up as if nothing had happened",
     "then": "“What was that?” said my minder. “What was what?” I said. We left it there. But all the rest of that day my minder went about in front of me, moving anything that had a corner on it.",
     "end": "Anything that had a corner on it"
    },
    {
     "say": "Make a fuss",
     "then": "I made quite a big one. My minder came straight down, and said, “Which one was it?” I showed them. My minder told that ring exactly what it was, in front of all the others. It's been as good as gold ever since.",
     "end": "As good as gold"
    }
   ]
  },
  "h-day": {
   "later": true,
   "when": {
    "where": [
     "held"
    ]
   },
   "say": "My minder would like a day off. “It's only a day,” said my minder. “I'd like to see the top.” But then somebody would have to hold on to the bottom.",
   "choose": [
    {
     "say": "Hold on to it yourself",
     "then": "You can't hold yourself up. I do know that. I did it until the evening. Then my minder came back down, and said that you could see for miles, and that it was a very long way up. “Have you always been this tall?” said my minder.",
     "end": "Have you always been this tall?"
    },
    {
     "say": "Go up together",
     "then": "So we both went, and nobody was holding on to anything. We looked at the view for a good while. Neither of us said a word about it. “It must be a very good tap,” said my minder, in the end.",
     "end": "It must be a very good tap"
    }
   ]
  },
  "h-visit": {
   "later": true,
   "when": {
    "where": [
     "held"
    ]
   },
   "say": "I'm {kid}, and I've come a long way to see the tallest thing there is. {old} always said that if you went right down to the bottom, you'd find somebody holding on to it. So I went right down to the bottom. And there was.",
   "choose": [
    {
     "say": "“Do you want a hand?”",
     "then": "“You could do Thursdays,” they said. I'd only meant to be polite. But I looked up, and I thought about how much of it there was. I did Thursdays until my holiday ran out. It's not heavy. It's just that you don't like to stop.",
     "end": "You don't like to stop"
    },
    {
     "say": "“What happens if you let go?”",
     "then": "They looked over both shoulders. “Nothing,” they said, very low. “I dropped it once, to do up my shoe. It just stood there.” Then they took hold again, with both hands. “Don't tell it,” they said.",
     "end": "Don't tell it"
    }
   ]
  },
  "d-pond": {
   "later": true,
   "when": {
    "where": [
     "dip"
    ],
    "to": 2625
   },
   "say": "I've grown a good deal since then, and the pond's at the bottom of a very deep hole. It gets the sun for about ten minutes, at dinner time. The birds all stand in a row, and wait for it.",
   "choose": [
    {
     "say": "Send some sun down",
     "then": "It's only mirrors. If I can't do that, I don't know what I'm for. It goes in at the top, and down, and round the corner, and it's morning for as long as they want. Nobody's said anything. But one of them has moved its nest six inches.",
     "end": "Six inches"
    },
    {
     "say": "Bring the pond up",
     "then": "I did it very slowly, so as not to spill. It took eleven years. When it got to the top, all the ducks were facing the same way. I think that they'd been enjoying the ride.",
     "end": "So as not to spill"
    }
   ]
  },
  "d-bike": {
   "later": true,
   "when": {
    "where": [
     "dip"
    ]
   },
   "say": "People come to the dip to learn things. It's out of the way, and it's soft, and there's nobody to see you except for a bird. Today it was {old}, with a bicycle.",
   "choose": [
    {
     "say": "Give some advice",
     "then": "“Don't think about it,” I said. “It's all right for you,” said {old}, out of the reeds. I said that it had taken me five hundred years. {old} stood up, and looked at me, right to the top. Then {old} got back on.",
     "end": "Got back on"
    },
    {
     "say": "Look the other way",
     "then": "I've got forty-six eyes, and I shut every one. I heard a bell, and a splash, and some language. Then for a long time there was nothing. And then there was the bell again, going round, and round, and round.",
     "end": "Some language"
    }
   ]
  },
  "n-pencil": {
   "later": true,
   "say": "My minder measures me every year. You stand up very straight against something, and somebody draws a line over your head. The only trouble is finding something for me to stand against.",
   "choose": [
    {
     "say": "Use the sky",
     "then": "I stood up as straight as I could. My minder went a long way off, and shut one eye, and held up the pencil. “You've grown,” said my minder. They always say that. But this time I could see it for myself.",
     "end": "They always say that"
    },
    {
     "say": "Measure your minder instead",
     "then": "So now we do it the other way about. I draw the line, and my minder stands there, not breathing, which is easy for a robot. There's only ever been the one line. “No change,” I say. “Oh, good,” says my minder.",
     "end": "No change"
    }
   ]
  },
  "n-slouch": {
   "later": true,
   "say": "You can see the Mirror from where we live, a long way out. It's a small gold dot. {old} looks at it through the telescope every night, before supper, and every night {old} says the same thing. “It's slouching.”",
   "choose": [
    {
     "say": "Let it know",
     "then": "{kid} sent it a message. It said: STAND UP STRAIGHT. It takes a good while to get there, and a good while to get back. Then one night {old} looked, and wiped the telescope, and looked again. “There,” said {old}. “That didn't hurt, did it?”",
     "end": "That didn't hurt, did it?"
    },
    {
     "say": "Have a look for yourself",
     "then": "I looked for a long time. I said that it was only a dot, and I didn't see how a dot could slouch. “You have to know it,” said {old}. Then I noticed that {kid}, and I, and everybody else at the table, had sat up.",
     "end": "Everybody else at the table"
    }
   ]
  },
  "n-baby": {
   "later": true,
   "say": "There's a baby in the town by the old lift. It's the first for a good few years. This morning it got hold of the leg of a table, and pulled itself up, and stopped, and looked straight into one of my eyes.",
   "choose": [
    {
     "say": "Keep very still",
     "then": "“Don't say anything,” said my minder. So I didn't. I held every one of my rings steady, everywhere. It let go of the table, and did four steps, and sat down. I'm the tallest thing that there's ever been. I've never seen anybody get so high up.",
     "end": "Four steps"
    },
    {
     "say": "Explain how it's done",
     "then": "“You need a ring,” I said, “that goes right round the world in an hour.” The baby listened to all of it. I've never had anyone listen so well. Then it let go of the table, and did it some other way.",
     "end": "Some other way"
    }
   ]
  },
  "n-bottom": {
   "later": true,
   "say": "The bottom layer has asked for a word. It's been under all the others since the very beginning, and it's never said a thing. It would like to know, if it's no trouble, what it's like at the top.",
   "choose": [
    {
     "say": "Let it have a turn",
     "then": "It took nine years, and everybody had to budge down. It looked at the stars for a week. Then it asked, very politely, if it could go back. It said that there was nothing on top of it, and it couldn't get to sleep.",
     "end": "It couldn't get to sleep"
    },
    {
     "say": "Go down and thank it",
     "then": "I ought to have done it long ago. I told it how many of us there were now, one on top of another, and that none of us would be anywhere without it. It didn't speak for a bit. “I thought it was just me,” it said.",
     "end": "I thought it was just me"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "nothing-falls-off",
 "edition": 2,
 "title": "Nothing falls off the end",
 "who": "The Mirror, its minder, and whoever wants to look something up",
 "about": "Things have always gone all the way round the Mirror, and then off the end. Today, for the first time, something doesn't. Now it has to decide what to do with everything.",
 "year": 2706,
 "start": "end",
 "on": "Go on: the Mirror, years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle"
  ],
  "drop": [
   "a cup",
   "a plate",
   "a jug",
   "the good teapot"
  ],
  "toy": [
   "rabbit",
   "bear",
   "penguin",
   "elephant"
  ]
 },
 "knots": {
  "end": {
   "say": "I'm the Mirror, and things have always fallen off the end of me. Somebody goes by, and the light of it goes all the way round, and then it gets to the end, and that's that. I'd never minded. It made room for the next one.",
   "to": "edge"
  },
  "edge": {
   "say": "The last thing there today was my minder, cleaning the glass. That was twenty-nine years ago. It's taken all that time to come round. It was right on the edge. One more wipe, and it would be gone. I was watching. I do try to see them off.",
   "to": "grow"
  },
  "grow": {
   "say": "And it didn't go. I waited, and it still didn't go. I put on more than a light-second every second now, so the end of me gets further off faster than anything can catch up with it. My minder went on wiping. Nothing's going to fall off any more.",
   "to": "cup"
  },
  "cup": {
   "say": "I told my minder. “What, nothing?” said my minder. Not for six hundred and thirty thousand years, I said. And my minder dropped {drop}. We both looked at the bits. “That's in, then,” I said.",
   "to": "think"
  },
  "think": {
   "say": "It's one thing to have people passing through. You say good morning. It's different when they're stopping. I've got everybody now, and everything they do, and more of it every minute, and I've never once thought about where I'd put it.",
   "choose": [
    {
     "say": "Get it sorted out",
     "to": "sort"
    },
    {
     "say": "Show your minder the oldest thing",
     "to": "show"
    },
    {
     "say": "Have a look over the end",
     "to": "over"
    }
   ]
  },
  "sort": {
   "say": "I started with two piles. There was one for things that matter, and one for things that don't. I did the very first day. There was a wedding, and a ship coming in, and somebody going all over the house for their other shoe. “Which pile's the shoe?” said my minder.",
   "choose": [
    {
     "say": "Things that matter",
     "set": {
      "where": "sorted"
     },
     "then": "So I put it there. But then there was the person who was helping them look. And there was the dog, who knew. By teatime there was only the one pile, and it had everything in it. “That's not a pile,” said my minder. “That's the floor.”",
     "end": "That's the floor"
    },
    {
     "say": "Things that don't",
     "set": {
      "where": "sorted"
     },
     "then": "“Are you sure?” said my minder. So I had another look. They never did find it. They went to the wedding in one shoe and one boot. And at the end of the night, that was who everyone was dancing with. I've still got the other pile. There isn't anything on it.",
     "end": "One shoe and one boot"
    },
    {
     "say": "It could have a pile of its own",
     "set": {
      "where": "sorted"
     },
     "then": "That was a very good idea, and I was pleased with it. I did the same for the ship. I did the same for the bride's hat. By Friday I'd got nine hundred million piles, with one thing on each. “Well,” said my minder, “at least it's tidy.”",
     "end": "At least it's tidy"
    }
   ]
  },
  "show": {
   "say": "It's the oldest thing that I've got, and it always will be. Everybody who ever comes to look will get to it in the end. So I fetched my minder. We watched it together, the cloth going round and round. “I've missed a bit,” said my minder.",
   "choose": [
    {
     "say": "“You did, yes”",
     "set": {
      "where": "first"
     },
     "then": "“And that's the one we're keeping?” said my minder. I said that I hadn't picked it. So my minder went and got the cloth, and did that corner again, twenty-nine years late. That's the newest thing I've got. I've got one at each end now.",
     "end": "One at each end"
    },
    {
     "say": "“I'm glad that it's this one”",
     "set": {
      "where": "first"
     },
     "then": "There've been kings, I said. I had all of those, and they've gone. There've been whole cities. And what it's going to start with is somebody cleaning the window. “Well, it would,” said my minder. “Or you couldn't see the rest.”",
     "end": "You couldn't see the rest"
    }
   ]
  },
  "over": {
   "say": "There's nothing there, of course. It's only dark. But I stood there for a long time. That's where they all went. I'd had hundreds of years of people, and I'd let every one of them go. I hadn't known that I was going to be able to keep things.",
   "choose": [
    {
     "say": "Say so",
     "set": {
      "where": "gone"
     },
     "then": "“I'd have held on,” I said. My minder came, and stood next to me. “I remember some of them,” said my minder. “Shall I tell you?” It took until the spring. I don't keep sounds, only the light. But I've got all of that. You should see the hands.",
     "end": "You should see the hands"
    },
    {
     "say": "Leave them in peace",
     "set": {
      "where": "gone"
     },
     "then": "They'd never asked to stop. I thought about that. They'd gone by with their collars up, and a loaf under one arm, and it was getting late. They weren't falling off anything. They were only going home.",
     "end": "They were only going home"
    }
   ]
  },
  "s-gate": {
   "later": true,
   "when": {
    "where": [
     "sorted"
    ]
   },
   "say": "Somebody's written, to ask if I could possibly lose something for them. It was a Tuesday. They were by a gate, and they said a thing to somebody, and they've never stopped thinking about it. They've put the time.",
   "choose": [
    {
     "say": "“I can't do that”",
     "then": "But I told them that I only keep the light, so nobody can hear what it was. You're by a gate, I said. You say something. Then the other person laughs. It was a good while before they wrote back. “They laughed?” they said.",
     "end": "They laughed?"
    },
    {
     "say": "“I'll see what I can do”",
     "then": "I can't lose anything. But I can put something in front of it. So if you ever go by that gate, on that Tuesday, you'll find that there's a horse in the way. It's quite a big one. I borrowed it from the Wednesday.",
     "end": "I borrowed it from the Wednesday"
    }
   ]
  },
  "s-dull": {
   "later": true,
   "when": {
    "where": [
     "sorted"
    ]
   },
   "say": "I've found the dullest minute that I've got. I wasn't looking for it. It's a corridor, and there's nobody in it. There's a chair.",
   "choose": [
    {
     "say": "Watch it to the end",
     "then": "Right at the very end, somebody puts their head round the door, and looks at the chair. They look so pleased. Then they go away again. I've watched it four hundred times. I know everything that's ever happened, and I don't know what that was.",
     "end": "They look so pleased"
    },
    {
     "say": "Show it to somebody",
     "then": "I sent it to {old}, who'd been having a bad week. The next night {old} asked if I'd put it on again. There are six hundred of them now who have it on, at about ten o'clock. They say that they've never slept so well.",
     "end": "Never slept so well"
    }
   ]
  },
  "f-wave": {
   "later": true,
   "when": {
    "where": [
     "first"
    ]
   },
   "say": "It's got about that I keep things. So now they all come and wave. They come in their best clothes, and they stand in front of an eye, and wave, and hold things up. I've got nine years of nothing but waving.",
   "choose": [
    {
     "say": "Ask them just to carry on",
     "then": "They did try. But you've never seen such carrying on. They poured out tea as if there'd be a prize for it. There was one man who came in through his own front door eleven times, until he'd got it right.",
     "end": "Until he'd got it right"
    },
    {
     "say": "Wait",
     "then": "It was the next summer. A family had come to wave, and one of them had a stone in her sandal. She sat down on the step to see to it, with her tongue out. They all stood round and gave advice. They'd forgotten that I was there. I've got that.",
     "end": "I've got that"
    }
   ]
  },
  "f-second": {
   "later": true,
   "when": {
    "where": [
     "first"
    ]
   },
   "say": "Everybody asks to see the oldest thing that I've got. Today I had {kid} here, and {kid} wanted to know what the second oldest was. Nobody's ever asked me that.",
   "choose": [
    {
     "say": "Look",
     "then": "It's the same window, a second later. My minder's stood back, to see how it looks, and then turned round. That's all it is. But in the first one, you only get the back.",
     "end": "You only get the back"
    },
    {
     "say": "Let {kid} guess",
     "then": "“It'll be the cloth,” said {kid}, straight away. “It'll be the cloth, going back in the bucket.” So I looked, and it was. I asked {kid} how anyone could possibly have known that. {kid} gave me a look. “I've got chores,” said {kid}.",
     "end": "I've got chores"
    }
   ]
  },
  "g-nine": {
   "later": true,
   "when": {
    "where": [
     "gone"
    ]
   },
   "say": "The ones who went away say that they've got something of mine. It's nine days long. It went off the end of me the year that they left, and they caught it, and they've had it on a wall ever since. Would I like to borrow it?",
   "choose": [
    {
     "say": "Watch it",
     "then": "It was raining. I'd forgotten that I used to have rain. I watched every day of it, very slowly. Then it got to the platform, and the last of them, and it stopped, and I waited for it to go. And it didn't go anywhere. It had come in at the front.",
     "end": "It had come in at the front"
    },
    {
     "say": "Send them something back",
     "then": "I sent them what I'd got of theirs. I can see them from here, if I use all my eyes at once. It was a street, in the evening, and everybody going along it. They wrote straight back. “Is that what we look like?” they said.",
     "end": "Is that what we look like?"
    }
   ]
  },
  "g-hat": {
   "later": true,
   "when": {
    "where": [
     "gone"
    ]
   },
   "say": "My minder's still telling me about the ones that I lost. We do an hour every night. We've got as far as a man in a green hat, going into a shop. My minder can't remember what he did next.",
   "choose": [
    {
     "say": "“Make it up”",
     "then": "“You can't make it up,” said my minder. “It's got to be right.” We sat there. “He came out with a goose,” said my minder, after a bit. I looked at my minder. “He might have,” said my minder.",
     "end": "He might have"
    },
    {
     "say": "Leave a gap for him",
     "then": "So we did. It's about as long as a street, with a green hat going in at the one end. I go and look at it, now and then. There's nothing to see. But I've a feeling that he's doing very well in there.",
     "end": "He's doing very well in there"
    }
   ]
  },
  "n-toy": {
   "later": true,
   "say": "Nobody loses anything now. If you can't find it, you ask the Mirror where you put it. I'm the one who does the tidying in our house, and {kid}'s {toy} has been missing since Monday.",
   "choose": [
    {
     "say": "Ask the Mirror",
     "then": "It was very tactful about it. It said that it did know. It asked me if I was sure that I'd like it to say so in front of {kid}. So I went and had another look, by myself, behind the cooker, where I'd put it.",
     "end": "It was very tactful"
    },
    {
     "say": "Look for it yourselves",
     "then": "It took all day. We found a glove, and two spoons, and a letter that I'd thought I'd posted. We found the {toy} last of all. “That was good,” said {kid}, and went off to lose it again.",
     "end": "Went off to lose it again"
    }
   ]
  },
  "n-day": {
   "later": true,
   "say": "You can ask to see any day you like, as long as it isn't too long ago. {old} has been meaning to for years. This morning {old} got dressed up, and put a hat on, and off we went.",
   "choose": [
    {
     "say": "Go in with {old}",
     "then": "{old} asked for a Thursday. It was us, round the table. We were having soup, and somebody was telling a long story, and nobody was listening. It went on until the washing up. “I thought there'd be more to it,” I said. “No,” said {old}. “That was it.”",
     "end": "That was it"
    },
    {
     "say": "Wait outside",
     "then": "I'd brought a book, but {old} was only in there for a minute. “Didn't they have it?” I said. “Oh, they had it,” said {old}, doing up the coat. “I just wanted to see if I'd got it right.” I asked if it was right. “Nearly,” said {old}. “Mine's better.”",
     "end": "Mine's better"
    }
   ]
  },
  "n-opinion": {
   "later": true,
   "say": "“So what do you make of it?” said my minder, today. I said, of what? “All of it,” said my minder. “Everybody. You've had them for long enough. You must think something.”",
   "choose": [
    {
     "say": "Say what you think",
     "then": "I took until the Friday over it. Then I said that, as far as I could tell, they're mostly looking for something, and it's mostly in their other hand. “That's very good,” said my minder, and went off to look for the cloth.",
     "end": "In their other hand"
    },
    {
     "say": "Ask for a bit longer",
     "then": "“There's no hurry,” said my minder. It's only that there's always more. I'd very nearly made up my mind about them, last week. And then somebody got all the way home, and turned round, and went back to shut a gate.",
     "end": "Went back to shut a gate"
    }
   ]
  }
 }
},
{
 "format": "mirror-tale-v1",
 "id": "past-the-elevators",
 "edition": 2,
 "title": "Past the elevators",
 "who": "Visitors, with a key",
 "about": "There's a front door key that's been handed down for 380 years. The Earth is still there, but it's downstairs now, a week away in the lift. Somebody has come to try it.",
 "year": 2882,
 "start": "key",
 "on": "Go on: {kid}, years later",
 "slots": {
  "kid": [
   "Wren",
   "Ada",
   "Tomas",
   "Noor",
   "Ivo",
   "Pim",
   "Sunniva",
   "Kofi",
   "Mei",
   "Alba",
   "Rafi",
   "Juno",
   "Oskar",
   "Lien",
   "Teo",
   "Zadie",
   "Bram",
   "Isolde",
   "Milo",
   "Anouk",
   "Dev",
   "Saoirse",
   "Hana",
   "Lars"
  ],
  "old": [
   "my mother",
   "my father",
   "Gran",
   "Grandad",
   "my aunt",
   "my uncle"
  ],
  "number": [
   "nineteen",
   "twenty-three",
   "thirty-one",
   "seven"
  ],
  "thing": [
   "half a plate",
   "a doorbell",
   "one curtain",
   "the lid of a teapot"
  ]
 },
 "knots": {
  "key": {
   "say": "There's a key in our family. It's been handed down for three hundred and eighty years. It's for the front door. Nobody can say what the door was like. But {old} always told us that we'd only popped out.",
   "to": "desk"
  },
  "desk": {
   "say": "The Mirror's so big now that it's grown right past the tops of the old lifts. So when you go to see the Earth, you land on a roof, and go indoors, and ask at a desk. “It's downstairs,” they say.",
   "to": "lift"
  },
  "lift": {
   "say": "It's a week in the lift. It has thirty seats, and it says MIND THE DOORS. You get a bit heavier every day. {kid} had never weighed anything much before. By Wednesday {kid} was lying on the floor, and said that it wasn't fair.",
   "to": "others"
  },
  "others": {
   "say": "Everybody had brought something. There was a man with {thing}. There was a woman who had a recipe, and all it said was “the usual”. Nobody asked anybody anything. But on the last night we all got them out, and put them on our knees.",
   "to": "street"
  },
  "street": {
   "say": "The doors opened, and there was a street. The Mirror had gone up all round it, and over the top, and left it just as it was. It was dark. Each lamp came on as we got to it. There were forty front doors. “Which one's ours?” said {kid}.",
   "choose": [
    {
     "say": "Try the key in all of them",
     "to": "doors"
    },
    {
     "say": "Ask the Mirror",
     "to": "ask"
    },
    {
     "say": "Sit down for a minute",
     "to": "step"
    }
   ]
  },
  "doors": {
   "say": "It didn't fit the first one, and it didn't fit the second. By the time we'd done six there was a queue behind us, and it was everybody from the lift, not saying anything. And then, at number {number}, it turned.",
   "choose": [
    {
     "say": "Go in",
     "set": {
      "where": "home"
     },
     "then": "There was a coat on the hook, and one cup in the sink. There was a note by the door. It said: MILK, STRING, BACK BY FOUR. {kid} looked at the clock. “We're a bit late,” said {kid}, and washed up the cup.",
     "end": "Back by four"
    },
    {
     "say": "Knock first",
     "set": {
      "where": "left"
     },
     "then": "You can't just walk into somebody's house. So we knocked, and we waited for a decent time. “They've popped out,” said {kid}. So we wrote a note, to say that we'd called. Then we locked up, and put the key under the mat, where anybody would look.",
     "end": "Where anybody would look"
    },
    {
     "say": "Let the next person have a go",
     "set": {
      "where": "home"
     },
     "then": "It was a woman with a key of her own. It turned, too. So did the next one. It turned out that they'd only ever made the one sort of lock. “Well, that's handy,” she said. And we all went in, and had our tea.",
     "end": "They'd only ever made the one sort"
    }
   ]
  },
  "ask": {
   "say": "I DON'T KNOW, said the Mirror. THAT WAS BEFORE I COULD KEEP THINGS. It was very sorry about it. Then it said that there was just one thing. Somebody had been coming down here every Saturday, to do the steps. It had never liked to ask what for.",
   "choose": [
    {
     "say": "Go and look at the steps",
     "set": {
      "where": "home"
     },
     "then": "We went along with a lamp. We thought that ours might be the clean one. But they were all clean. Somebody had done every step in the street, all forty of them, every week, so that whoever it was that came home, theirs would be done.",
     "end": "Theirs would be done"
    },
    {
     "say": "Wait until Saturday",
     "set": {
      "where": "home"
     },
     "then": "It was an old robot, with a bucket. “I've kept it nice for you,” it said. “Which is yours?” We said that we didn't know. It looked all the way along, and all the way back. “I expect it's this one,” it said, and it moved the bucket, so that we could get by.",
     "end": "I expect it's this one"
    }
   ]
  },
  "step": {
   "say": "We sat down on the nearest one. I've had that key round my neck since I was ten. I've thought about that door such a lot. It's green, or else it's blue, and there's a cat. And here were forty of them. And thirty-nine of them weren't it.",
   "choose": [
    {
     "say": "Let {kid} decide",
     "set": {
      "where": "key"
     },
     "then": "{kid} looked at the key, and then at all the doors. “If we try it,” said {kid}, “then we'll know.” We thought about that. We went the whole way home again. It's a week. When they asked us, we both said, “Green,” at once.",
     "end": "We both said, “Green”"
    },
    {
     "say": "Talk to the man with {thing}",
     "set": {
      "where": "key"
     },
     "then": "He'd sat down on the next step along. “I thought I'd feel something,” he said. I said, so did I. We sat there, not feeling it, for about an hour. It was the best hour of the whole trip. I've still got the key. He writes to us every Christmas.",
     "end": "The best hour of the whole trip"
    }
   ]
  },
  "h-latch": {
   "later": true,
   "when": {
    "where": [
     "home"
    ],
    "to": 2990
   },
   "say": "We live in the old street now. Somebody ought to. Every fortnight the lift comes in, and people get out with keys, and I hear them coming along, trying all the doors. Sooner or later they get to ours.",
   "choose": [
    {
     "say": "Let them try it",
     "then": "It's never the right key. But I leave the door on the latch, so when they turn it, it opens. You should see their faces. {kid} says that it's a fib. I say that it's a latch.",
     "end": "I say that it's a latch"
    },
    {
     "say": "Put up a sign",
     "then": "It said SOMEBODY LIVES HERE. I thought that would settle it. They all stood in front of it, and read it out to one another. Then they asked, would I mind, and had their picture taken with it.",
     "end": "Somebody lives here"
    }
   ]
  },
  "h-drop": {
   "later": true,
   "when": {
    "where": [
     "home"
    ],
    "to": 2980
   },
   "say": "{kid} can't get used to the way that things fall down here. Where we come from, you let go of a cup, and it waits for you. We've got two cups left.",
   "choose": [
    {
     "say": "Let {kid} practise",
     "then": "{kid} sat at the top of the stairs all morning, with a box of spoons. By dinner time {kid} had worked it out. “It isn't the spoons,” said {kid}. “It's the floor. It wants everything back.”",
     "end": "It wants everything back"
    },
    {
     "say": "Tie everything on",
     "then": "We did it with string, to the ceiling, so that nothing could get away. Then {old} came down on a visit, and walked in, and saw it all hanging there. {old} took a cup out of the air, and sat down. “Oh, that's better,” said {old}.",
     "end": "Oh, that's better"
    }
   ]
  },
  "l-note": {
   "later": true,
   "when": {
    "where": [
     "left"
    ]
   },
   "say": "We once left a note in a house in the old street, to say that we'd called, and there was nobody in. It was years ago. I'd have said that it was only a joke. This morning we had an answer.",
   "choose": [
    {
     "say": "Open it",
     "then": "It said: SO SORRY TO HAVE MISSED YOU. WE'D ONLY POPPED OUT. It was signed with our name. I looked at {old}, and {old} looked at {kid}, and {kid} looked at the ceiling. I've put it with the important papers.",
     "end": "We'd only popped out"
    },
    {
     "say": "Save it",
     "then": "It's on the shelf, behind the clock. People ask us how we can bear not to open it. But it's nice to have one to come. “We know who it's from, anyway,” said {kid}.",
     "end": "We know who it's from"
    }
   ]
  },
  "l-mat": {
   "later": true,
   "when": {
    "where": [
     "left"
    ],
    "to": 2990
   },
   "say": "The key's still under the mat, as far as anybody knows. {old} has started to worry about it, at night. Anyone could walk in, says {old}. Anyone at all.",
   "choose": [
    {
     "say": "Go down and check",
     "then": "It was there. So was somebody else's. So was somebody else's after that. There were fifty-one keys underneath that mat, and it wouldn't lie flat. We counted them, and we put them all back.",
     "end": "It wouldn't lie flat"
    },
    {
     "say": "“That's what it's there for”",
     "then": "{old} thought it over. “I suppose they'd feed the cat,” said {old}. There hasn't been a cat for four hundred years. I said that I was sure they would.",
     "end": "I was sure they would"
    }
   ]
  },
  "k-copies": {
   "later": true,
   "when": {
    "where": [
     "key"
    ]
   },
   "say": "There are a lot of us in the family now, and there's only the one key. So we had some made. Then we had some more made. Now {kid}'s got them all out on the table, and nobody can say which is the old one.",
   "choose": [
    {
     "say": "Find out",
     "then": "We weighed them. We smelled them. {old} bit one. In the end {kid} got tired of it, and put all of them on the same ring. “They'd all open the same door,” said {kid}.",
     "end": "They'd all open the same door"
    },
    {
     "say": "Share them out again",
     "then": "“But then we'll never know who's got it,” said {kid}. No, I said. So everyone took one, and had a good look at it, and put it somewhere very safe.",
     "end": "Somewhere very safe"
    }
   ]
  },
  "k-door": {
   "later": true,
   "when": {
    "where": [
     "key"
    ]
   },
   "say": "{kid} has built a door. There isn't any wall. It just stands there, in the middle of the floor, in its frame. It's taken weeks. {kid} made the lock last, so that it would fit our key.",
   "choose": [
    {
     "say": "Go through it",
     "then": "I wiped my feet. I don't know why. I turned the key, and I went through, and I stood there. It was the same room. “Well?” said {kid}. “It's smaller than I remember,” I said.",
     "end": "Smaller than I remember"
    },
    {
     "say": "Ask what colour it's going to be",
     "then": "There were nine of us in the room, and we'd each always known what colour it was. So we did it one at a time. It's had nine coats now. The one on top's a sort of brown. But we've all seen ours go on.",
     "end": "We've all seen ours go on"
    }
   ]
  },
  "n-desk": {
   "later": true,
   "when": {
    "to": 2990
   },
   "say": "I work on the desk, up on the roof. People come in off the ships, and the first thing they say is, “We're from here.” They've never been. Their grandparents had never been. I always say, “Oh, yes? Which part?”",
   "choose": [
    {
     "say": "Write down what they tell you",
     "then": "“There was a hill,” they say, “and a shop on the corner.” I've got it all in a book. I made a map from it once. It's got one hill, and one shop, and there are nine thousand people living next door to it.",
     "end": "One hill and one shop"
    },
    {
     "say": "Tell them that it's downstairs",
     "then": "And they all do the same thing. They look down at the floor. Then they look at their feet. And then they move over, just a little bit, so as not to be standing on it.",
     "end": "So as not to be standing on it"
    }
   ]
  },
  "n-stone": {
   "later": true,
   "when": {
    "to": 2990
   },
   "say": "{old} went down to see the Earth, and came back with something in one pocket. It was a stone. You're not meant to. The Mirror's using all of it, every bit, and it counts.",
   "choose": [
    {
     "say": "Ask why that one",
     "then": "“It was just there,” said {old}. I said that it looked very ordinary. “It is,” said {old}. “There were lots of those. That's what I wanted. Everybody else will have brought back a good one.”",
     "end": "There were lots of those"
    },
    {
     "say": "Own up",
     "then": "So we rang the Mirror, and we said that we'd got one of its stones. There was a bit of a silence. I KNOW, it said. I'VE ALLOWED FOR IT.",
     "end": "I've allowed for it"
    }
   ]
  },
  "n-lead": {
   "later": true,
   "when": {
    "to": 2990
   },
   "say": "We met two sisters in the lift, going down. They'd brought a dog's lead, and there wasn't a dog. It had come to them from their mother, and it had come to her from hers. They'd all kept it by the door, in case.",
   "choose": [
    {
     "say": "Go for a walk with them",
     "then": "We went the whole length of the old street. They held it out a bit to one side, and they stopped at all the lamp posts. Nobody laughed. We'd got about halfway back when {kid} looked round. “It's pulling,” said {kid}.",
     "end": "It's pulling"
    },
    {
     "say": "Ask what the dog was called",
     "then": "They looked at each other. They'd never been told. “We've always just said, ‘Come on, then,’” they said. I expect that was it, I said. I expect that's what it came to.",
     "end": "Come on, then"
    }
   ]
  },
  "n-roof": {
   "later": true,
   "when": {
    "from": 2995
   },
   "say": "We'd come all that way to see the Earth, and the desk on the roof was shut. There was a card on it. It said: NOT MUCH LEFT. PLEASE ASK ANYWHERE. And there we were, with a key.",
   "choose": [
    {
     "say": "Ask anywhere",
     "then": "I felt a fool. But I said it, to the nearest bit of wall. I said that we'd got a key, and it was for a front door, and it was green, or else it was blue. There was a bit of a silence. WIPE YOUR FEET, it said.",
     "end": "Wipe your feet"
    },
    {
     "say": "Try the key on the desk",
     "then": "There was a drawer at the bottom, with a lock on. {kid} gave it a go, and it turned. There was nothing in there but another key, just like ours, and it had a label on it. It said: SPARE.",
     "end": "It said: SPARE"
    }
   ]
  },
  "n-popped": {
   "later": true,
   "say": "{kid} asked me when we're going home. I said that we were at home. “No,” said {kid}. “I mean the one that we popped out from.”",
   "choose": [
    {
     "say": "“When we've got the milk”",
     "then": "{kid} went and found a bag, and the good shoes. We walked all round the block. We got some milk. “Is it nearer now?” said {kid}. A bit, I said. Every little helps.",
     "end": "Every little helps"
    },
    {
     "say": "“I don't think we are”",
     "then": "{kid} looked at the shelf, and the lamp, and the stain that looks like a duck. “Then somebody had better tell them,” said {kid}. So we went and stood at the window, and shouted that we were stopping here, and not to wait tea.",
     "end": "Not to wait tea"
    }
   ]
  }
 }
}
];
