# Simulation design

## Time

- 1 real second = 4 game minutes at 1x speed (a day lasts about 6 minutes). 2x and 4x speeds are available.
- A season lasts 7 days: Spring, Summer, Autumn, Winter. The last two days of autumn are Halloween.
- Citizens age half a year per day.

## Citizens

Every citizen has:

| Need | Decays | Restored by |
|---|---|---|
| Hunger | 4.5/h | food stalls, restaurants, markets, eating at home (costs a little) |
| Energy | 3.2/h | sleeping at home (night owls and lazy citizens sleep later) |
| Fun | 3.6/h | attractions, strolling, pets, a little at home |
| Social | 3.0/h | venues with friends, plazas, partners at home |
| Hygiene | 2.8/h | toilets, home (faster near a water tower) |
| Shopping | 1.3/h | shops, kiosks, markets, pet shop |
| Comfort | (tracks the environment) | beauty, low pollution, no litter, service coverage, parks |

**Happiness** is a weighted mix of needs, adjusted for having a home, a job, money, a partner, friends,
a pet, taxes, illness, grief and recent great experiences.

**Decision making** (`Decide()` in `citizens.c`):

1. Sick? Go to a clinic.
2. Night time and tired? Go home and sleep.
3. Work hours and employed? Go to work (each citizen has a slightly different shift).
4. Animal lover with money? Maybe adopt a pet at the pet shop.
5. Otherwise rank needs by urgency (weighted by traits) and pick the best reachable venue, scoring
   need gain × trait affinity × venue rating − distance − price (frugal citizens care more).
6. Nothing urgent: stroll around, or relax at home.

If a citizen can't satisfy a need, they say so ("I'm starving and there's nowhere to eat!"), which tells
you what to build next.

**Variety:** each citizen remembers the last 5 kinds of place they visited (food stall, restaurant,
arcade ... toilets and clinics don't count). Every repeat in that memory cuts what a visit restores:
×1, ×0.74, ×0.59, ×0.49 ... for fun, social and shopping, and half as much for hunger. Venue choice
weighs this, so citizens spread out over what the town offers, and they complain when there is
nothing new ("Food Stall... every single day."). Two copies of the same building don't help; a
different kind of place does. The memory is short-term and isn't saved.

**Traits** change decay rates and venue preferences: Thrill Seekers love coasters, Spooky citizens love the
haunted graveyard (especially at night and at Halloween), Geeks love the arcade and the space museum, Loners
avoid crowds, Neat Freaks hate litter, and so on.

**Relationships:** citizens at the same venue may become friends (more likely with shared traits). Friends
meeting again may fall in love. Couples have babies if their home has room. When someone dies, their friends
grieve, for longer if there's no cemetery.

**Home only covers the basics.** Eating at home costs money and only tops up a very hungry citizen;
home showers are weak without a water tower; staying in is barely fun. Food, toilets, shops and venues
are what keep people happy.

**Moving out:** if happiness stays below 30% for a day, a citizen leaves town, and the notification names
their worst need.

## Buildings

Each building definition (`defs.c`) is either a single model with random variants or a composite of many
parts from different packs, with optional part animations (spin, bob, pendulum sway) and an optional ride
path that vehicles follow (coasters, karts, toy train).

Non-decorative buildings need a walkable tile (road or path) touching their footprint. The front, shown as
a yellow arrow while placing, is preferred.

Kinds:

- **Home**: residents.
- **Shop / Venue**: jobs, capacity, ticket price, need gains, visit duration. Staffing level and ticket price
  affect satisfaction and the venue's rating.
- **Work**: industry. Produces export income per worker-hour, pollutes.
- **Energy**: wind and solar produce income and offset pollution.
- **Service**: coverage radius for fire, health, police, water and pets.
- **Cemetery**: holds the departed.
- **Decor**: beauty only.

## Economy

Income:

- Ticket and shop sales (all businesses belong to the town; tourists pay double).
- Wage tax (the tax slider) and daily rent.
- Factory exports and clean energy.

Expenses:

- Construction and daily upkeep.
- Raiders (if there's no police coverage).

Being in debt makes every citizen unhappier and stops newcomers from arriving.

Higher taxes and prices bring in more money but make citizens unhappy, and fewer newcomers arrive.

## Policies

Toggled in the Policies window (`P`). Each is paid every morning: a base cost plus a cost per
resident. If the treasury goes negative, every policy is suspended.

| Policy | Daily cost | Effect |
|---|---|---|
| Street Sweepers | $40 + $1.0/resident | litter fades 2.0/day instead of 0.3, food litter dropped less often |
| Neighbourhood Watch | $30 + $0.8/resident | raiders a third as often; uncovered raiders caught half the time |
| Tourism Campaign | $150 + $0.5/resident | twice the tourist arrival chance |
| Community Festivals | $20 + $3.0/resident | +5 happiness for every resident |
| Clean Air Act | $60 | factory pollution halved, factory exports −25% |

## Growth

Every hour during the day, newcomers arrive (walking in from the edge road with luggage) if there is free
housing, there is work (few jobless adults), the treasury is not in debt, and the town's appeal (average
happiness + rating − taxes) is high enough. Homes alone don't grow a town: jobs have to keep up.

## Town requests

Every few hours a resident asks the mayor for something (`requests.c`). The request is chosen from what
the town actually lacks: the lowest average need, jobless adults, full housing, a missing clinic, fire
station, police or water tower, plus occasional thrill-ride, greenery, happiness and growth goals. Each
request has a deadline (18 to 36 game hours) and a cash reward that scales with population.

- Met: cash (+25% per consecutive success, up to ×2), +3 rating, and a town-wide mood boost.
- Missed: −4 rating, a town-wide mood dip, and the streak resets.

## Rendering notes

- Lighting is computed in linear space into a half-float HDR target. Textures and vertex colours are
  converted from sRGB, so light falloff, bloom and tonemapping behave physically.
- `lit.fs`: hemisphere ambient, wrapped-diffuse sun or moon, Blinn-Phong specular, fresnel sky rim, a cheap
  ambient-occlusion term that darkens the bottoms of walls, up to 32 point lights, distance fog, and night
  window glow (pale-blue glass texels in the city kits light up randomly per building). A `SKINNED`
  define enables GPU skinning for characters.
- Shadows: a 2048² depth map rendered from the sun (or moon) around the camera target. The depth texture
  uses hardware compare mode, so each of the 12 rotated Poisson taps is itself a bilinear 2×2 PCF. That gives
  soft edges without banding. Normal-offset bias removes acne, and shadows fade out at the map border.
- Contact shadows: soft rounded-square blobs under buildings, trees, people, cars and pets, drawn onto the
  terrain before the scene.
- Post stack (`bright.fs`, `blur.fs`, `composite.fs`, `fxaa.fs`): soft-knee bright pass at quarter
  resolution, 2× separable Gaussian, then bloom + exposure + ACES + split-toning + saturation/contrast +
  vignette, then FXAA. Grading parameters change with time of day and season.
- Characters share one model per type; `UpdateModelAnimationBones` poses them right before each draw.
  Accessories (glasses, sunglasses) follow the head bone.
- The sky is an equirectangular panorama sampled per pixel, blending day, morning and night panoramas
  (alien sky on Halloween nights, space sky on the title screen).
