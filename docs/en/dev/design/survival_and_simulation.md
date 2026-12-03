# Survival and Simulation Design

_Cataclysm: Fault Lines — living design guide_

**Status:** Adopted design principles, agreed system-level decisions, and working directions for further review. Unresolved mechanics and balancing values require separate design decisions before implementation.

## 1. Purpose

Fault Lines is a survival RPG. Survival should give the player reasons to explore, acquire resources, develop capabilities, seek out other people, and prepare for difficult situations. The simulation should make the world responsive and support meaningful interactions between gameplay systems.

Survival is not an end in itself. Once a character has secured reliable food, water, shelter, and equipment, the game should allow them to pursue more ambitious goals. Maintaining basic survival should become easier as a reward for progression, not an obligation that grows to occupy an increasing share of play.

The game inherits numerous systems from Cataclysm: Dark Days Ahead and Bright Nights. Some were designed to model reality in considerable detail; others have already been simplified, disabled by default mods, or partially removed. Evaluate them against the intended Fault Lines experience rather than assuming either upstream's design decisions remain appropriate.

This guide extends the project's [core design philosophy](../guides/design_document.md). Use it when reviewing survival mechanics, considering simulation changes, or designing content that depends on them.

## 2. Design principles

### 2.1 Start with the player experience, not the simulation

Before deciding what the game should track, establish what the player should be able to do, what choices they should face, and what consequences they should experience.

For example, food should give the player a reason to find supplies, plan expeditions, learn to cook, and establish reliable sources of nourishment. It does not follow that the game needs to simulate individual vitamins, digestive organs, or body fat to accomplish those things.

Choose the simplest representation that produces the intended gameplay. Preserve depth where interactions between systems create interesting choices. Do not equate the number of tracked variables with depth.

### 2.2 Meet basic needs; reward going beyond them

For ordinary recurring survival needs, prefer a baseline-and-benefits model:

- **Unmet baseline:** Meaningful consequences when the character fails to meet an essential need, such as starvation or dehydration.
- **Adequate baseline:** Normal character functioning when the essential need is met. The player should not need to optimize every aspect of survival to avoid additional penalties.
- **Improved condition:** Benefits for investing in better resources, skills, equipment, services, or preparation.

An adequate meal should sustain the character. A well-prepared meal can provide more calories, improve morale, or improve health. A character does not need to suffer a vitamin deficiency to make vitamins useful.

Apply this principle where appropriate, not as a universal rule that every mechanic must provide only buffs. Injuries, hostile environments, contamination, combat exertion, and other hazards should still have consequences. A trait or mutation can create distinctive limitations if those limitations are part of an interesting character choice.

Avoid turning an optional benefit into an implicit requirement. If ordinary enemies, recovery rates, or activities are balanced around maintaining an optimal buff, the buff has effectively become another maintenance obligation.

### 2.3 Progress should reduce routine survival burden

Early in a playthrough, acquiring basic resources can be a substantial challenge. As the player develops skills, accumulates equipment, establishes a base, or gains access to settlements, reliable survival should become a realistic accomplishment.

A player who has secured a water supply or reliable food production should benefit from that achievement. Do not manufacture new deficiencies or increase consumption solely to ensure that the player must continue managing the same problem.

Improved quality, convenience, portability, reliability, and optional benefits can keep resources relevant after their basic acquisition is no longer difficult.

### 2.4 Reward decisions, not repeated inputs

Distinguish a meaningful survival decision from the actions needed to carry it out.

Choosing whether to carry more food, bring better protective clothing, or delay an expedition until supplies are available is a decision. Repeatedly opening a menu to consume a routine item is generally not.

Evaluate the frequency of required interactions as well as their complexity. A simple mechanic can become tedious when it demands constant attention. Prefer reducing repeated inputs over removing meaningful resource constraints.

### 2.5 Gameplay takes precedence over realism

Realism is useful when it helps players understand the world or produces interesting interactions. It is not a requirement to reproduce the real-world process accurately.

Cooking may increase effective calories even if the real-world energy content would not increase proportionally. A bed may improve recovery through a simple modifier rather than a detailed sleep model. What matters is whether the result is intuitive, useful, and balanced.

Avoid adding realistic limitations when they provide no corresponding gameplay benefit. Preserve believable relationships between actions and outcomes without insisting on physiological or physical accuracy.

### 2.6 Make consequences understandable

A player should be able to understand:

- What condition they are in and whether it requires attention.
- What an item, activity, or service will do for them.
- Why a relevant penalty or benefit is occurring.
- What they can do to improve their situation.

Prefer a small number of meaningful player-facing conditions over several overlapping meters that cannot be interpreted independently. Exact numerical values may be useful when comparing items or planning expeditions, but players should not have to reconstruct internal formulas to make routine decisions.

Keep information and interactions consistent with the [UI development guide](../guides/user_interface.md).

### 2.7 Reuse existing gameplay effects

Before adding a new statistic, resource pool, status effect, or subsystem, determine whether an existing mechanism can achieve the desired result.

Food can improve morale or general health. Equipment can change stamina consumption. Shelter can improve rest or protection from weather. New mechanics are justified when existing ones cannot express a valuable player experience, not simply because a more specialized representation is possible.

Review overlapping systems together. Hunger and stored calories, fatigue and sleep deprivation, and morale and focus are examples of concepts whose interactions should be understood before deciding whether separate tracking is worthwhile.

### 2.8 Preserve valuable relationships between systems

A mechanic may be worth keeping because of the other gameplay it enables. For example:

- Food spoilage gives refrigeration, electricity, preservation, and storage a purpose.
- Environmental exposure gives clothing, shelter, and seasonal preparation a purpose.
- Injuries give medicine, recovery, and healthcare services a purpose.
- Equipment maintenance gives tools, repair skills, parts, and specialist merchants a purpose.

Simplification should preserve these relationships where they produce worthwhile decisions. Removing an internal representation does not require removing every gameplay outcome that depended on it.

### 2.9 Support character and settlement progression

Survival systems should provide useful opportunities for specialization through skills, traits, mutations, CBMs, equipment, and access to faction services.

A character who learns to cook should have reasons to prepare food beyond simply being able to eat. A character with a metabolic adaptation should experience a meaningful difference in provisioning or dietary choices. A settlement with developed facilities should offer conveniences or benefits that make it worth visiting.

Avoid requiring every character to pursue the same optimal routine. Where possible, let different playstyles achieve adequate survival through different combinations of resources and capabilities.

### 2.10 Prefer the intended game over optional workarounds

Evaluate the effective default game, including its enabled mods, configuration, and actual code paths. A mechanic present in source or data is not necessarily active in ordinary gameplay.

When Fault Lines adopts a simplification as a design decision, prefer making it part of the base game rather than relying indefinitely on a default mod or hidden option that reverses unwanted behavior.

Do not remove shared infrastructure merely because one use of it is obsolete. Trace dependencies and preserve meaningful behavior before removing unused code, data, settings, items, descriptions, and tests.

## 3. System review method

Use the following process for each system or closely related group of systems.

### Step 1 — Establish the current behavior

Inspect the relevant source, data, defaults, and enabled mods. Identify:

- What is tracked, what changes it, and how often it is updated.
- What the player sees and how they interact with it.
- What effects it has on the character or world.
- Which traits, mutations, CBMs, items, skills, activities, and other systems depend on it.
- Differences between player and NPC behavior, or active and off-screen simulation, where relevant.

Distinguish effective behavior from dormant, experimental, or disabled functionality. Record gaps that require further investigation rather than inferring behavior from names or historical documentation.

### Step 2 — Define desired gameplay effects

Describe the player experience independently of the existing implementation:

- What is the ordinary baseline, if applicable?
- What meaningful consequences should occur when it is not met?
- What benefits should be available for exceeding it?
- What choices should the player make, and how frequently?
- How should the mechanic change in importance as the character progresses?
- What other gameplay should the mechanic support?

Do not decide on meters, formulas, durations, or code changes until the desired effects are clear.

### Step 3 — Assess the existing mechanisms

Classify each mechanic using the following dispositions:

| Disposition | Meaning                                                                          |
| ----------- | -------------------------------------------------------------------------------- |
| Retain      | Existing behavior supports the desired gameplay.                                 |
| Simplify    | Preserve useful gameplay effects with less internal or player-facing complexity. |
| Rebalance   | Keep the mechanism but adjust rates, magnitude, duration, or availability.       |
| Redesign    | The desired gameplay cannot be achieved satisfactorily by the existing behavior. |
| Remove      | The mechanic has no sufficient gameplay value or is redundant.                   |
| Defer       | A decision depends on another system review or further evidence.                 |

Consider the cost of a mechanic in player attention, interface complexity, content maintenance, testing, and simulation performance. Compare that cost with the actual experience it enables.

### Step 4 — Agree on the design and phase in changes

Define player-visible behavior and identify affected systems. Preserve useful content and dependencies. Make changes in manageable phases rather than rewriting several interdependent simulations simultaneously.

Prefer this order where practical:

1. Establish the intended player-facing effects and balancing baseline.
2. Remove or consolidate obsolete and disabled behavior where the consequences are understood.
3. Simplify the underlying representation while preserving intended outcomes.
4. Adjust existing content, rates, and benefits to support the new experience.
5. Verify behavior, update UI and documentation, and playtest before moving on to dependent systems.

The order is not a requirement to remove functionality before its replacement is ready. Keep the game coherent at the end of each phase.

Balance primarily against Survivor difficulty. Do not introduce additional difficulty-specific survival modifiers without a gameplay reason.

## 4. First review: food and nutrition

### 4.1 Current context

Fault Lines already inherits substantial nutrition simplifications from Bright Nights. The current effective default game disables dietary vitamin requirements through Simplified Nutrition (`novitamins`) and bypasses ordinary NPC food requirements through `no_npc_food`.

The character still tracks calories in two places: recently consumed food in the stomach and stored bodily energy. Hunger is derived from their combined total. Metabolism consumes stored energy over time. Body weight is calculated from height and a fixed BMI rather than dynamically changing with calorie intake.

The existing nutrient infrastructure also represents non-vitamin substances, including mutagenic toxins and food classifications used by dietary restrictions. Removing vitamin requirements does not by itself justify deleting that infrastructure.

These observations describe the starting point for design, not requirements to preserve the current implementation.

### 4.2 Intended player experience

Eating is necessary for survival. Eating well is an opportunity to improve the character's condition.

A character who obtains enough ordinary food and water should be able to survive and function normally without tracking a balanced diet. Cooking, higher-quality food, and supplements should be attractive because they offer additional value, not because failing to consume them creates nutritional deficiencies.

Food should support the following gameplay:

| Purpose                   | Player experience                                                                                |
| ------------------------- | ------------------------------------------------------------------------------------------------ |
| Survival                  | Find and consume enough food to remain alive and functional.                                     |
| Expedition planning       | Choose supplies based on quantity, portability, shelf life, and availability.                    |
| Resource progression      | Move from scavenging toward reliable food sources, cooking, preservation, trade, or agriculture. |
| Character differentiation | Benefit from dietary adaptations, metabolic traits, mutations, and CBMs.                         |
| Quality of life           | Improve morale and health through better meals and amenities.                                    |

### 4.3 Desired effects

Keep the primary food effects small in number and distinct in purpose.

| Effect               | Direction                                                                                                                                                                                                                     |
| -------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Calories / satiation | Basic energy supply; more effective food extends the time between meals.                                                                                                                                                      |
| Hydration            | Food and drinks may satisfy thirst; water acquisition and safety remain meaningful.                                                                                                                                           |
| Morale               | Enjoyable food and cooking improve mood. Ordinary food should not require a compensating morale routine.                                                                                                                      |
| General health       | Good nutrition and supplements improve general health above the normal baseline, supporting healing and resistance to and recovery from appropriate diseases (see [General health](#5-general-health)).                       |
| Physical recovery    | Possible secondary benefit, to evaluate with healing and stamina.                                                                                                                                                             |
| Rest and alertness   | Preserve useful beverage and stimulant effects as temporary alertness rather than permanent fatigue removal (see [Fatigue, sleep, and rest](#6-fatigue-sleep-and-rest)); evaluate additional food-related effects separately. |

Calories, morale, and general health are the initial primary effects for nutrition design. Hydration is a related basic survival need. Additional recovery, rest, or alertness benefits are possibilities, not a requirement to add new buffs or statistics.

Contaminated food, poisoning, parasites, and biologically incompatible diets are distinct hazards, not failures to optimize an ordinary diet. Preserve worthwhile consequences from those conditions.

### 4.4 Cooking

Cooking should offer benefits beyond making ingredients edible. Better preparation can increase effective calorie yield, improve morale, and potentially improve general health. Preservation remains valuable for extending shelf life and supporting travel.

The exact relationship between preparation, recipes, ingredients, and skill should be designed during the cooking review. It need not obey realistic caloric conservation if a higher yield produces better gameplay.

Different food choices should remain useful in different circumstances. A freshly prepared meal may be desirable at home or in a settlement, while preserved food is more useful on a long expedition. More complex recipes need not be universally superior on every measure.

Cooking and reliable food services should remain useful after basic food acquisition is solved, creating ongoing value for food merchants, settlement amenities, and character specialization.

### 4.5 Vitamins and supplements

Do not reintroduce individual dietary micronutrient requirements, macronutrient ratios, or dynamic body composition management.

Generic vitamins and nutritional supplements may remain valuable consumables. Their purpose should be to provide a positive benefit rather than prevent deficiency. Generic vitamins and nutritional supplements should improve general health, which supports healing and disease resistance and recovery. Calories remain the energy supplied by food. The magnitude and duration of supplement benefits remain open (see [General health](#5-general-health)).

Taking supplements should be desirable in appropriate circumstances. Not taking them should not make an otherwise adequately nourished character deficient.

### 4.6 Working directions for implementation

These are proposals to guide further investigation, not a committed implementation specification:

| Mechanic                | Working direction                                                                                                                    |
| ----------------------- | ------------------------------------------------------------------------------------------------------------------------------------ |
| Calorie accounting      | Retain calories as the underlying energy measure; investigate a single reserve rather than separate stomach and body stores.         |
| Digestion timing        | Investigate removal, preserving meaningful outcomes such as illness-related loss of nutrition where appropriate.                     |
| Hunger and starvation   | Determine how often food should matter, how much reserve is desirable, and when unmet needs should cause consequences.               |
| Dietary micronutrients  | Permanently remove requirements and obsolete deficiency content, rather than relying on a default mod to suppress them.              |
| Nutrient infrastructure | Preserve useful toxin tracking and ingredient-based dietary classifications; simplify or separate their representation if warranted. |
| Metabolism              | Preserve meaningful trait, mutation, and CBM differences.                                                                            |
| Body size and weight    | Preserve physical size and mass where they matter to gameplay; do not reintroduce nutrition-driven weight management.                |
| Food quality            | Use morale and the agreed positive general health system; review morale and balance food benefits separately.                        |
| NPC nutrition           | Continue the simplified baseline without routine food, water, or vitamin management; evaluate companion needs in their own context.  |

Do not select new reserve capacities, meal intervals, buff magnitudes, stacking rules, or final starvation penalties as part of this guide. Those decisions depend on the intended pace of ordinary play and the related physiology reviews.

### 4.7 Guardrails for food benefits

- An ordinary adequately fed character is the balancing baseline, not a character with every available nutritional benefit active.
- Benefits should be understandable and proportionate to the effort or resources needed to obtain them.
- Avoid requiring repetitive consumption of multiple foods or supplements to maintain an optimal set of bonuses.
- Prefer a few meaningful effects to a large catalog of narrowly differentiated food buffs.
- Do not add arbitrary penalties for dietary monotony. Reduced enjoyment or lack of an optional benefit is different from introducing a new deficiency.
- Preserve distinct food niches such as long shelf life, portability, calorie density, convenience, enjoyment, and dietary compatibility.

## 5. General health

**Status:** Adopted design direction. Numerical balancing, disease-specific behavior, and implementation details remain open.

### 5.1 Current context

The inherited system tracks current general health (`healthy`) and a separate, decaying target (`healthy_mod`). Actual health gradually approaches that target. Food, supplements, radiation, sleep deprivation, drugs, and other conditions influence the target, but the player receives limited feedback about their eventual effects.

General health currently influences natural resting healing and the healing contribution of bandaging and disinfection. The generic disease system supports health-based resistance, but its use in base-game disease definitions is limited. Disease resistance and recovery need further review rather than assuming that all illnesses currently respond to general health.

### 5.2 Intended player experience

General health represents the character's capacity to recover from injuries and resist or recover from illness. It is distinct from body-part HP, stamina, fatigue, and morale.

Ordinary food and adequate basic survival should support normal recovery without requiring the player to maintain an elevated health statistic. Eating well, taking supplements, or gaining access to appropriate medical services and character capabilities should provide a noticeable recovery advantage.

### 5.3 Agreed gameplay effects

| Effect                | Design decision                                                                             |
| --------------------- | ------------------------------------------------------------------------------------------- |
| Natural healing       | Positive general health improves natural recovery from injuries.                            |
| Medical recovery      | Positive general health improves the healing contribution of appropriate medical treatment. |
| Disease resistance    | Positive general health reduces susceptibility to appropriate diseases.                     |
| Disease recovery      | Positive general health improves recovery from appropriate illnesses.                       |
| Combat and maximum HP | Do not use general health to directly increase maximum HP, combat attributes, or damage.    |

Disease-specific benefits should respect the nature of the condition. Good general health should not automatically confer universal immunity, substitute for necessary treatment, or eliminate meaningful environmental hazards.

### 5.4 Agreed mechanical direction

- Track a single nonnegative general health value. Zero represents normal health and baseline recovery, not sickness or deficiency.
- Positive inputs increase general health directly. Remove the separate target and convergence mechanism.
- Elevated health gradually returns to baseline. Missing optional benefits must not reduce health below zero.
- Nutritious food, generic vitamin supplements, appropriate medical services, mutations, and CBMs can improve health. Preserve meaningful differences between these sources.
- Benefits should be noticeable within ordinary play, persist long enough to avoid frequent upkeep, and be bounded to prevent excessive stacking or repetitive consumption from becoming optimal.
- Communicate the current health condition and its recovery benefits through the existing UI. Players should be able to understand how a food, supplement, or service improves their condition.

### 5.5 Harmful conditions

Distinguish not obtaining an optional benefit from suffering a specific harmful condition. Ordinary food, lack of dietary variety, and not taking supplements must not cause negative general health.

Rotten food, radiation exposure, drug misuse, and severe sleep deprivation may still have meaningful consequences. Prefer specific effects that communicate their cause, such as illness, radiation sickness, addiction, or exhaustion, rather than routing them through a generic negative health statistic. Where a harmful condition should impair healing or disease recovery, express that consequence directly through the relevant effect.

Review existing health-related mutations, enchantments, artifacts, and CBMs before removing the old model. For example, preserve meaningful benefits and dependency trade-offs of the Leukocyte Breeder where appropriate, without retaining a negative health target solely for that purpose.

### 5.6 Open decisions and dependencies

- Maximum health, accumulation and decay rates, magnitude of healing benefits, and the relative effectiveness of food, supplements, and other sources.
- Which diseases respond to general health, how resistance is applied, and how recovery is accelerated without bypassing necessary treatments.
- How health-related benefits combine with rest quality, injuries, pain, and medical treatment. General health and rest quality should remain distinct, complementary recovery inputs (see [Fatigue, sleep, and rest](#6-fatigue-sleep-and-rest)); integrate these benefits into existing injury and medical mechanics as established in Section 9. Exact recovery modifiers remain open.
- How to adapt existing harmful effects, mutation and CBM modifiers, item data, and player-facing descriptions to the single-value model.

These decisions should be resolved before implementing or balancing the affected mechanics. Do not treat the existing healing multipliers or disease thresholds as the final design targets.

## 6. Fatigue, sleep, and rest

**Status:** Adopted design direction. Stamina recovery and morale interactions are established in Sections 7 and 8; numerical modifiers, recovery rates, thresholds, and durations remain open.

### 6.1 Current context

The inherited system tracks fatigue and sleep deprivation separately. Both accumulate during wakefulness, but stimulants can directly reduce fatigue without resolving accumulated sleep deprivation. Each statistic has its own thresholds and consequences, including overlapping penalties and involuntary sleep.

Comfort currently influences the chance of falling asleep, sleep deprivation recovery, and the quality of rest used by healing calculations. It does not directly accelerate ordinary fatigue recovery. Pain, stimulants, environmental conditions, mutations, and CBMs also influence sleep or recovery. Some restful activities already support healing without requiring sleep.

### 6.2 Intended player experience

Sleep is a basic survival need. Adequate sleep enables normal functioning; better sleep provides additional benefits. The interesting decisions are whether to continue an expedition, where to rest safely, and whether to invest in comfortable accommodations or character capabilities that reduce the need for sleep.

The player should be able to choose their sleeping schedule. Ordinary safe sleeping conditions should be sufficient, including basic or improvised bedding when necessary. Better beds, vehicle accommodations, and settlement amenities should provide noticeable advantages rather than merely prevent penalties.

Distinguish three concepts without introducing three persistent survival meters:

| Concept      | Gameplay role                                                                                                    |
| ------------ | ---------------------------------------------------------------------------------------------------------------- |
| Fatigue      | The accumulated need for sleep over extended periods of activity.                                                |
| Rest quality | How effectively the character recovers during sleep or restful activities, based on conditions and capabilities. |
| Well Rested  | A proposed temporary benefit following sufficient high-quality sleep.                                            |

### 6.3 Agreed mechanical direction

- Retain fatigue as the single underlying sleep requirement. Remove the separate sleep deprivation statistic and its redundant accumulation, recovery, and symptom systems.
- Fatigue should accumulate predictably while awake, subject to meaningful trait, mutation, and CBM modifiers. Sleeping should directly reduce fatigue.
- Moderate tiredness should primarily inform the player; adequate rest should allow normal functioning. Severe exhaustion should reduce performance through a small number of clear effects. Extreme exhaustion should retain the possibility of forced sleep.
- Distinguish actual fatigue from temporary alertness. Stimulants should temporarily suppress the perceived effects of fatigue rather than permanently remove the need for sleep. Their effectiveness should diminish at severe exhaustion; stimulant use must not indefinitely substitute for sleeping. Sedatives and sleep aids should promote sleep or temporarily impair alertness rather than artificially increase the underlying sleep requirement. See Section 10.
- Retain comfort as a property of sleeping or resting conditions. Better comfort should directly improve fatigue recovery during sleep and healing during rest. Do not introduce an additional persistent sleep-quality statistic.
- Preserve meaningful environmental interruptions and sleeping constraints, such as severe cold, nearby threats, pain, and the effects of stimulants. Simplify opaque or repetitive failed sleep checks and communicate the reason when sleep is difficult.
- Preserve alarms, natural waking, useful sleeping aids, and distinctive mutation and CBM capabilities. Adapt capabilities tied to sleep deprivation rather than keeping the redundant statistic solely for them.
- Keep NPC sleep requirements simplified; do not turn companion sleep schedules into a routine management obligation.

### 6.4 Interactions with other systems

| System                  | Design direction                                                                                                                                                                                                                                                                                              |
| ----------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Stamina                 | Fatigue and restorative sleep should primarily affect stamina recovery, not maximum capacity. Severe exhaustion can slow recovery; high-quality sleep can improve it for a meaningful portion of the waking day. See Section 7 for the agreed stamina recovery relationship and provisional balancing values. |
| Natural healing         | Retain improved healing during sleep and other restful activities. Better rest conditions should improve recovery.                                                                                                                                                                                            |
| Medical recovery        | Rest quality, general health, and medical treatment are complementary inputs to healing. Preserve meaningful benefits from combining treatment with good rest.                                                                                                                                                |
| General health          | Keep mostly independent. Do not reduce general health for sleep deprivation or automatically grant general health for good sleep. Good rest already contributes directly to recovery.                                                                                                                         |
| Disease recovery        | Consider improved recovery during rest where appropriate to the disease; integrate where appropriate during the general health and rest implementation; preserve existing injury and treatment mechanics (see Section 9).                                                                                     |
| Morale and focus        | Comfortable, restorative sleep should provide a sustained morale benefit. Use the existing morale-to-focus relationship rather than a separate direct learning bonus (see Section 8).                                                                                                                         |
| Combat and action speed | Prefer a limited set of consequences: reduced stamina recovery and reduced action speed at severe exhaustion, followed by forced sleep at extreme exhaustion. Avoid overlapping reductions to multiple core attributes or direct combat bonuses from good sleep.                                              |
| Nutrition               | Retain ordinary energy and hydration requirements. Do not introduce special nutritional or metabolic requirements for ordinary sleep; preserve meaningful exceptional capabilities such as hibernation.                                                                                                       |
| Pain and exposure       | Pain and genuinely adverse environmental conditions can disrupt sleep. Retain meaningful preparation through shelter, appropriate clothing, bedding, and heating or cooling.                                                                                                                                  |

General health, medical treatment, and rest quality should have distinct roles. General health represents the body's capacity to recover; treatment represents care provided; rest quality represents recovery conditions. Avoid counting the same benefit twice through unnecessarily compounded modifiers.

Preserve healing during appropriate sedentary activities, such as reading, so that an injured player can use recovery time productively rather than having to sleep continuously.

### 6.5 High-quality sleep and sustained benefits

High-quality sleep should remain useful even when the character is uninjured. The preferred direction is a single temporary Well Rested effect following sufficient restorative sleep, with improved stamina recovery and positive morale as its intended benefits. Use existing effect and morale mechanisms rather than introducing an additional resource pool.

A short nap should reduce fatigue without necessarily granting the full benefit. The quality and duration of sleep may influence the strength or duration of the benefit. It should last long enough to reward ordinary sleeping routines rather than encourage repeated naps or buff maintenance. Do not add direct bonuses to strength, damage, accuracy, or other combat attributes merely for sleeping well.

The benefit concept and its stamina recovery and morale roles are adopted. Its numerical balance and duration remain provisional. Preserve the existing morale-to-focus relationship.

### 6.6 Accommodation and character progression

Basic safe ground or floor sleeping should be functional. Improvised bedding, sleeping bags, vehicle beds, proper beds, and well-equipped bedrooms can progressively improve recovery and the benefits of sleep. This gives portable expedition equipment, vehicle construction, personal bases, and settlement accommodation services practical value.

Preserve character differentiation where it supports meaningful playstyles. Examples include reduced sleep requirements, insomnia, different waking characteristics, hibernation, and mutation-specific preferences for soil, water, or webs. Retain useful CBM capabilities such as reliable sleep initiation through Soporific Induction and reduced sleep requirements through Synaptic Regeneration, adapting the latter to the single-fatigue model.

These examples describe intended gameplay roles, not a requirement to retain every inherited implementation or introduce new accommodation systems.

### 6.7 Open decisions and dependencies

- Baseline waking and sleeping cadence, fatigue accumulation and recovery rates, and thresholds for severe and extreme exhaustion.
- Comfort categories and the magnitude of their effects on fatigue recovery and healing.
- Stimulant duration, fatigue suppression, sedative effects, and melatonin recovery benefits; adapt existing drug effects, addiction, and withdrawal as established in Section 10.
- Final stamina recovery modifiers (see Section 7), and the magnitude and duration of restorative sleep benefits.
- Magnitude and duration of restorative sleep morale benefits, using the existing morale and focus systems (see Section 8).
- Healing and disease recovery balance across general health, treatment, rest, mutations, and CBMs.
- Sleep initiation, interruptions, and player-facing information; preserve existing pain and environmental exposure interactions as established in Sections 9 and 11.
- Adaptation of inherited traits, CBMs, NPC handling, effects, item data, and tests that depend on sleep deprivation or direct stimulant-driven fatigue reduction.

Do not treat current fatigue thresholds, comfort modifiers, or illustrative benefit values as final balance targets. The design should be verified against the cadence of ordinary Survivor gameplay.

## 7. Stamina and physical exertion

**Status:** Adopted direction for targeted improvements. Preserve the existing stamina system; recovery modifiers, Athletics benefits, and skill progression rates require balancing and focused testing.

### 7.1 Current context and scope

Stamina represents short-term physical exertion, distinct from fatigue (the need for sleep) and general health (recovery from injury and illness). It already creates useful tactical decisions through melee combat, running, equipment encumbrance, carried weight, and recovery between encounters. Low stamina affects dodging, melee effectiveness, attack costs, running, and some martial arts techniques.

The current system is generally in a good state. Do not undertake a broad stamina redesign. Prioritize the connection between fatigue and stamina recovery, and make Athletics a more meaningful and achievable form of character progression. Preserve existing expenditure, recovery, exhaustion, activity handling, movement, equipment, mutation, and CBM mechanics unless a targeted change requires adaptation.

### 7.2 Agreed recovery relationship

Fatigue and restorative sleep should modify stamina recovery, not maximum stamina. Ordinary tiredness should not impair recovery. Severe fatigue should reduce recovery, and the Well Rested effect from high-quality sleep should improve it for a meaningful portion of the waking day.

The following are initial balancing candidates, not final requirements:

| Condition   | Stamina recovery multiplier |
| ----------- | --------------------------: |
| Well Rested |                        125% |
| Normal      |                        100% |
| Tired       |                        100% |
| Dead Tired  |                         75% |
| Exhausted   |                         50% |

Apply the fatigue and Well Rested relationship coherently with existing recovery modifiers, including stimulants, encumbrance, mutations, and powered CBMs. Determine the interaction of Well Rested with increasing fatigue during balancing. Do not introduce an additional stamina pool or exertion-based calorie accounting.

### 7.3 Athletics: meaningful endurance progression

Athletics currently reduces stamina expenditure by approximately 3.33% per skill level, capped at about a one-third reduction. In practice, reaching levels above 6 is prohibitively slow, and the approximately 20% expenditure reduction at level 6 is not sufficiently noticeable to the player. Address both the reward and the progression rate.

Athletics should improve maximum stamina and expenditure efficiency. Its benefits should be substantial enough to reward sustained physical activity and distinguish conditioned characters from inexperienced survivors. Recovery remains primarily the domain of fatigue, restorative sleep, temporary effects, mutations, and CBMs. Preserve the distinct role of melee skill in weapon-specific efficiency. Preserve the existing one-point-per-level reduction in encumbrance on each body part, and account for its indirect endurance and combat benefits when balancing Athletics (Section 12).

The following table illustrates a possible starting balance: +5% base stamina capacity per Athletics level and a 2.5% reduction in stamina expenditure per level, through level 10. These are provisional values, not a finalized specification.

| Athletics | Maximum stamina | Stamina expenditure | Effective endurance |
| --------: | --------------: | ------------------: | ------------------: |
|         0 |            100% |                100% |               1.00x |
|         2 |            110% |                 95% |               1.16x |
|         4 |            120% |                 90% |               1.33x |
|         6 |            130% |                 85% |               1.53x |
|         8 |            140% |                 80% |               1.75x |
|        10 |            150% |                 75% |               2.00x |

Effective endurance here is maximum capacity divided by relative expenditure, excluding continuous recovery and other modifiers. This proposal trades some of the existing expenditure reduction for increased capacity. Evaluate actual endurance under representative movement and combat conditions before adopting the numbers, especially because recovery occurs during exertion.

### 7.4 Athletics training

The current training path awards Athletics practice through eligible stamina expenditure (approximately one practice point per 500 stamina before probabilistic rounding); Athletics uses the inherited internal skill identifier `skill_swimming`. Review this training mechanism alongside the skill experience curve, practice caps, and the existing reduction in expenditure at higher skill levels. Athletics is tagged `unaffected_by_focus`, as is Driving; declining focus is not the cause of slow Athletics progression.

An active character should develop Athletics organically through normal gameplay. Progression above level 6 should be realistically achievable without repeatedly running in circles or performing other artificial training routines. Higher levels should still represent substantial investment.

| Skill level | Intended progression                                                       |
| ----------: | -------------------------------------------------------------------------- |
|         0-2 | Inexperienced survivor.                                                    |
|         3-4 | Regularly active survivor.                                                 |
|         5-6 | Experienced, physically conditioned survivor.                              |
|         7-8 | Highly athletic character developed through sustained activity.            |
|        9-10 | Exceptional physical conditioning achieved through substantial investment. |

Do not award Athletics experience for involuntary stamina loss from illness or other adverse effects. Verify that ordinary activities provide meaningful opportunities for progression without rewarding repetitive exploitative behavior. Determine the exact training-rate adjustment only after inspecting the actual experience and practice mechanics.

### 7.5 Open decisions and verification

- Final fatigue and Well Rested recovery multipliers and their interaction with other existing recovery modifiers.
- Final Athletics capacity and expenditure curves, including interactions with mutation and CBM modifiers.
- Training rates and skill progression above level 6; verify the relevant skill experience and practice mechanics before changing them. Preserve the existing exemption from focus.
- Targeted tests and Survivor playtests comparing novice and experienced characters, sustainable exertion, recovery when exhausted or well rested, and Athletics progression through ordinary play.

The intended outcome is a noticeable benefit from good rest and physical conditioning without disrupting the existing tactical stamina system. Other possible stamina changes identified during review are not priorities for this phase.

## 8. Morale, focus, and skill rust

**Status:** Adopted direction. Preserve the existing morale and focus systems; permanently remove skill rust. Limit other changes to targeted adjustments justified by the survival redesign or demonstrated gameplay problems.

### 8.1 Current context

Morale aggregates positive and negative effects from food, comfort, entertainment, social interaction, personality, environmental conditions, and significant experiences. Individual effects have durations and caps, and the aggregation applies diminishing returns to stacking. Morale influences focus equilibrium, alongside pain and fatigue. Focus affects learning and is depleted by practice for most skills, creating diminishing returns on sustained training. Athletics and Driving are exempt from focus mechanics.

Low morale can restrict reading and crafting. Ordinary tiredness currently caps focus equilibrium at 80, even when morale is positive. Skill rust is disabled by default, but the inherited system still supports loss of skill experience and, in some modes, established skill levels.

### 8.2 Intended player experience

Preserve the meaningful roles already served by morale and focus:

- Reward better living conditions, enjoyable food, recreation, and social interaction through improved learning conditions.
- Support personality differences and meaningful emotional consequences of character experiences.
- Encourage variety in activities through diminishing returns on sustained skill training.
- Preserve the relevance of pain and severe exhaustion to learning.

Do not simplify or replace a functioning system solely because an alternative implementation would be simpler. Removing focus expenditure or replacing focus with a derived learning multiplier would materially change advancement pacing without an established gameplay need.

### 8.3 Agreed mechanical direction

| Mechanic                          | Direction                                                                                                                                      |
| --------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------- |
| Morale and its individual effects | Retain the existing system, including aggregation, duration, decay, and meaningful positive and negative effects.                              |
| Focus                             | Retain the existing pool, equilibrium, and expenditure during training.                                                                        |
| Skill progression                 | Preserve current general progression mechanics and activity-specific practice caps pending a dedicated character progression review.           |
| Skill rust                        | Permanently remove skill and experience deterioration from inactivity, including its configuration options and obsolete maintenance mechanics. |
| Restorative sleep                 | Provide a positive morale benefit through the existing system; do not add a separate direct learning bonus.                                    |
| Learning-related capabilities     | Preserve meaningful traits, mutations, and CBMs; review capabilities that depend specifically on skill rust.                                   |

Acquired skill levels and experience should represent durable accomplishments. Removing skill rust should not prevent temporary impairment from injuries or other conditions, nor should it require changing ordinary learning rates.

### 8.4 Targeted adjustments and open questions

Review the following as part of related system changes, rather than as a standalone morale or focus redesign:

- Optional comforts: prefer rewarding access to amenities over penalizing their absence. For example, consider replacing the penalty for eating without a table with a benefit for dining at one. Audit specific effects where relevant rather than removing negative morale indiscriminately.
- Sleep: integrate the agreed restorative sleep morale benefit using existing effect and morale mechanisms.
- Fatigue: review the current focus cap for ordinary tiredness in light of the adopted normal-functioning baseline in Section 6. Retain meaningful learning consequences from severe exhaustion and pain. Exact adjustments remain open.
- Activity restrictions: preserve existing morale-based reading and crafting restrictions for now; revisit them if playtesting demonstrates recurring frustration without worthwhile decisions.
- Skill rust dependencies: audit the Enhanced Memory Bank CBM and any traits, mutations, effects, descriptions, or tests that specifically depend on rust. Decide on useful replacement roles where needed; no specific replacement benefit is adopted yet.

Defer broader changes to morale, focus expenditure, learning rates, and general advancement pacing until a dedicated character progression review identifies concrete problems. The targeted Athletics changes in Section 7 remain in scope independently.

## 9. Injuries, pain, and medical treatment

**Status:** Adopted direction. Preserve the existing mechanics. Keep chronic pain disabled and integrate the previously agreed general health and rest changes. No independent injury or medical rebalancing is in scope.

### 9.1 Current context and intended player experience

Localized HP, acute pain, bleeding, wound infections, and broken limbs give combat and exploration consequences beyond the immediate risk of death. Injury location affects functionality and makes armor coverage meaningful. Pain can temporarily impair a character independently of remaining HP; painkillers reduce perceived pain without repairing the injury.

Bandaging and disinfection provide distinct healing-over-time benefits, with effectiveness influenced by supplies and First Aid. Splints support broken limb recovery, and antibiotics address infections. Natural recovery depends on health, rest, mutations, and other existing capabilities.

These systems already support worthwhile decisions: whether to stabilize a wound immediately, continue an expedition, return to safety, or seek treatment. Preserve them rather than introducing additional wound statistics, physiological simulation, or routine treatment obligations.

### 9.2 Agreed mechanical direction

| Mechanic                                              | Direction                                                                                                  |
| ----------------------------------------------------- | ---------------------------------------------------------------------------------------------------------- |
| Localized HP and limb functionality                   | Retain existing mechanics.                                                                                 |
| Acute pain and perceived pain                         | Retain existing accumulation, natural reduction, pain relief, and performance effects.                     |
| Chronic pain                                          | Keep disabled. Do not enable persistent injury-based minimum pain as part of this redesign.                |
| Bleeding, bite wounds, and infections                 | Retain existing conditions and treatments; integrate the agreed general health benefits where appropriate. |
| Broken limbs and splints                              | Retain existing mechanics and recovery behavior.                                                           |
| Bandaging, disinfection, and other medical treatments | Retain existing treatment mechanics and quality differences.                                               |
| First Aid                                             | Retain existing progression and treatment scaling.                                                         |
| Painkillers                                           | Retain existing mechanics and risks (see Section 10).                                                      |
| Natural and medicinal healing                         | Integrate the positive-only general health model and improved rest quality into existing calculations.     |

### 9.3 Integration with general health and rest

General health should improve natural and medicinal healing and appropriate infection resistance and recovery, as established in Section 5. Preserve the need for treatment when warranted by the condition. Baseline health must continue to support ordinary recovery.

Better rest conditions should improve existing healing during sleep and other appropriate restful activities, as established in Section 6. General health, medical treatment, and rest quality remain distinct, complementary inputs. Preserve existing pain-related sleep interruptions and the effect of perceived pain on focus.

The exact disease-specific resistance and recovery effects and combined recovery modifiers remain to be resolved when implementing the general health and rest changes. Do not use this integration as a reason to independently change baseline healing rates, injury penalties, treatment probabilities, or First Aid progression.

### 9.4 Scope boundaries

Professional medical services and advanced treatment options can develop through NPC and settlement content using the existing mechanics. This review does not authorize new medical services, hospital simulation, changes to serious-injury recovery duration, or a general rebalance of medical supplies and skills.

Verify existing injury and treatment behavior is preserved when implementing the agreed cross-system changes.

## 10. Drugs, addiction, and stimulants

**Status:** Adopted direction. Preserve the existing substance-use and medical drug systems. Adapt their dependencies on fatigue, sleep deprivation, and negative general health; no independent pharmaceutical redesign or general rebalance is in scope.

### 10.1 Current context and intended player experience

Substances have distinct roles through the existing signed stimulation statistic, substance-specific effects, painkiller effects, morale, medical treatment, and intoxication. Addiction tracks dependency intensity and satiation for different substance categories, with substance-specific withdrawal symptoms and eventual recovery through abstinence. Excessive use and dangerous combinations can cause adverse effects and overdose.

These mechanisms already provide useful short-term benefits, medical options, and meaningful risks. Preserve the player's ability to choose between temporary performance, symptom relief, sleep assistance, recreation, and longer-term consequences without adding a separate pharmaceutical simulation.

### 10.2 Agreed mechanical direction

| Mechanic                                                    | Direction                                                                                                                                       |
| ----------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------- |
| Signed stimulation statistic and substance-specific effects | Retain.                                                                                                                                         |
| Painkillers and other symptom management                    | Retain.                                                                                                                                         |
| Addiction, satiation, withdrawal, and recovery              | Retain existing mechanics and substance-specific differences.                                                                                   |
| Intoxication, adverse effects, and overdose                 | Retain existing mechanics and meaningful risks.                                                                                                 |
| Medical drugs                                               | Retain existing treatment roles.                                                                                                                |
| Stimulants and fatigue                                      | Replace permanent removal of actual fatigue with temporary suppression of fatigue-related consequences.                                         |
| Sedatives and sleep aids                                    | Replace artificial increases in actual fatigue used to promote sleep with temporary sleep-promoting or sedating effects.                        |
| Negative general health modifiers                           | Remove obsolete negative health contributions from drugs, beverages, medications, and withdrawal. Preserve meaningful specific adverse effects. |
| Melatonin                                                   | Adapt its restorative sleep benefit to the redesigned sleep recovery mechanics.                                                                 |
| Generic vitamins                                            | Improve general health through the agreed supplement model in Sections 4 and 5.                                                                 |

### 10.3 Actual fatigue versus temporary alertness

Actual fatigue represents the need for sleep, not a character's momentary level of alertness. Stimulants should temporarily mitigate the perceived or functional consequences of fatigue, while the underlying requirement for sleep continues to accumulate. Their ability to suppress fatigue consequences should diminish at severe exhaustion; they must not indefinitely prevent the need for sleep or bypass extreme exhaustion.

Sedatives can make the character sleepy, facilitate sleep initiation, or impair functioning without manufacturing an additional underlying need for sleep. Preserve distinct sleep-aid roles: some help the character fall asleep, while others improve recovery during sleep. Adapt melatonin to the latter role.

Use the existing stimulation statistic and temporary effect infrastructure where possible. Do not introduce another persistent alertness meter or recreate the removed sleep deprivation statistic. Preserve meaningful existing performance, stamina recovery, pain, intoxication, and withdrawal effects independently of this adaptation.

### 10.4 General health and adverse effects

Remove negative general health contributions from ordinary medications, caffeinated beverages, addictive substances, and withdrawal as part of the positive-only general health redesign. Existing risks such as addiction, withdrawal, intoxication, impaired performance, and overdose should remain.

Do not automatically introduce a substitute penalty for every removed negative health modifier. Where a serious substance-induced illness or injury has a meaningful gameplay role, retain or express its consequences through a specific effect rather than a generic negative health statistic.

### 10.5 Implementation dependencies and verification

Audit both data-defined and hardcoded substance effects when implementing the fatigue and general health changes. This includes direct fatigue modifiers on consumables, ongoing stimulant and sedative effects, withdrawal effects, sleep initiation checks, references to sleep deprivation, health modifiers, and descriptions. Preserve the intended role of each affected substance, including exceptional mutation and CBM interactions where relevant.

The precise duration and magnitude of temporary alertness and sedation, their interaction with actual fatigue and existing stamina recovery modifiers, and melatonin's recovery benefit remain balancing decisions within the sleep redesign. Verify that stimulant effects expire without permanently reducing fatigue, sleep aids do not create artificial sleep debt, and extreme exhaustion remains consequential.

Preserve existing addiction, intoxication, medical treatment, and overdose behavior except where adaptation is required by the adopted changes. No independent adjustment to caffeine dependency, withdrawal severity, drug potency, or general medication balance is authorized. Consider clearer player-facing descriptions of substance effects if needed to communicate the changed behavior.

## 11. Temperature, wetness, and environmental exposure

**Status:** Adopted direction. Preserve the existing environmental exposure system. No independent redesign or broad balancing review is in scope. Defer heating and cooling infrastructure to the infrastructure review.

### 11.1 Current context and intended player experience

Temperature is simulated per body part, accounting for ambient temperature, clothing warmth, wind resistance, humidity, sunlight, shelter, nearby heat sources, bedding, water temperature, mutations, and climate control. Wetness accounts for precipitation, immersion, protective equipment, and water tolerance. Temperature and wetness can affect morale, physical performance, hydration, sleep, and injury risk.

These mechanics support meaningful seasonal preparation, expedition planning, clothing selection, shelter, and character specialization. Appropriate clothing and shelter should allow players to manage ordinary environmental conditions; dangerous exposure should remain consequential. The existing simulation is generally in a good state and does not warrant additional scrutiny or redesign at this stage.

### 11.2 Agreed mechanical direction

| Mechanic                                               | Direction                                                                          |
| ------------------------------------------------------ | ---------------------------------------------------------------------------------- |
| Body-part temperature and environmental effects        | Retain existing calculations, thresholds, and consequences.                        |
| Wetness, drying, and waterproofing                     | Retain existing mechanics.                                                         |
| Frostbite, heat exposure, and thermal injuries         | Retain.                                                                            |
| Shelter, clothing warmth, wind resistance, and bedding | Retain.                                                                            |
| Temperature-related sleep disruption                   | Preserve existing behavior while integrating the agreed rest changes in Section 6. |
| Mutation and CBM adaptations                           | Retain.                                                                            |
| Heating and cooling infrastructure                     | Defer to the infrastructure review.                                                |

### 11.3 Scope boundaries

Do not independently rebalance mild exposure penalties, introduce additional exposure statistics, or redesign clothing and shelter interactions. The review identified possible inconsistencies in how wetness affects clothing warmth and how drenching increments are applied, but these have not been verified in gameplay and are not prioritized changes. Treat them as potential defects to investigate if encountered, not as approved redesign work.

Existing building and vehicle environmental protection should remain in place. Revisit opportunities for powered building heating and cooling as part of the infrastructure review, without presupposing a new HVAC simulation.

## 12. Clothing, layering, and encumbrance

**Status:** Adopted direction. Preserve the existing clothing, layering, and encumbrance systems. No independent changes are in scope.

### 12.1 Current context and intended player experience

Clothing and armor provide distinct combinations of protection, coverage, warmth, environmental resistance, storage, fit, layering compatibility, and specialized properties. Encumbrance affects different activities according to the body part involved, including melee accuracy, dodging, movement, stamina expenditure and recovery, aiming, and item handling. Layering penalties discourage excessive or incorrectly ordered equipment while allowing complementary garments. Fit and variable storage encumbrance provide useful equipment customization and preparation decisions.

The existing mechanics support different character builds, such as heavy melee fighters, lightly equipped martial artists, stealth specialists, firearms specialists, and expedition-focused survivors. Preserve these meaningful trade-offs. Equipment improvements should continue to provide distinctive capabilities rather than universally superior attributes.

### 12.2 Agreed mechanical direction

| Mechanic                                          | Direction                                                                  |
| ------------------------------------------------- | -------------------------------------------------------------------------- |
| Clothing layers, stacking, and ordering penalties | Retain.                                                                    |
| Body-part encumbrance and its effects             | Retain.                                                                    |
| Clothing fit and sizing                           | Retain.                                                                    |
| Variable storage encumbrance                      | Retain.                                                                    |
| Armor coverage and environmental protection       | Retain.                                                                    |
| Mutation and CBM interactions                     | Retain.                                                                    |
| Athletics-related encumbrance reduction           | Preserve and account for in the targeted Athletics balancing in Section 7. |

### 12.3 Athletics interaction

Athletics currently reduces calculated encumbrance by one point per skill level on each body part, clamped at zero. This provides meaningful indirect benefits to combat accuracy, mobility, stamina expenditure, and stamina recovery in addition to the direct stamina efficiency benefit. Preserve this existing relationship and account for it when balancing the proposed stamina capacity and expenditure changes. Do not independently increase the encumbrance reduction.

### 12.4 Scope boundaries

No separate layering, encumbrance, clothing fit, or armor mechanics redesign is authorized. Detailed balancing of specific clothing and armor items belongs in a dedicated equipment review, not this survival-system review.

## 13. Related system reviews

The following is a review agenda, not a list of approved changes. Apply the principles above to each area and update this guide as decisions are made.

| Review area                            | Systems to examine                                                                                                           | Main design question                                                                                                                               |
| -------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------- |
| Nutrition and hydration                | Hunger, calories, digestion, metabolism, vitamins, thirst, food properties                                                   | What makes acquiring and consuming food and water worthwhile without unnecessary maintenance?                                                      |
| Rest and exertion                      | Targeted stamina recovery and Athletics balancing, as established in Sections 6 and 7                                        | How should the adopted recovery modifiers and Athletics progression be balanced?                                                                   |
| Physical health                        | Targeted integration of general health and rest with healing and infection; remaining disease-specific and radiation effects | How should the adopted recovery benefits be integrated while preserving injury and treatment mechanics (Sections 5, 6, and 9)?                     |
| Psychological condition and substances | Targeted morale, focus, stimulant, sedative, and supplement integration                                                      | Preserve morale, focus, and existing substance mechanics; remove skill rust and adapt fatigue and general health dependencies (Sections 8 and 10). |
| Environmental exposure and clothing    | Reviewed: preserve existing temperature, wetness, clothing, layering, and encumbrance systems (Sections 11 and 12)           | No independent changes prioritized; defer heating and cooling to infrastructure review.                                                            |
| Resource sustainability                | Spoilage, preservation, water, agriculture, animal husbandry                                                                 | What makes reliable resource production and storage rewarding?                                                                                     |
| Equipment maintenance                  | Damage, repair, corrosion, fouling                                                                                           | Which maintenance needs create interesting trade-offs rather than repetitive tasks?                                                                |
| Creature ecology                       | Evolution, corpse revival, carrion, reproduction, fungal growth                                                              | Which world changes create worthwhile threats and opportunities?                                                                                   |
| Infrastructure                         | Vehicles, electricity, water systems, construction, heating and cooling                                                      | Which capabilities create meaningful options for bases, settlements, and travel?                                                                   |
| Simulation architecture                | Time scaling, activity skipping, active areas, off-screen updates                                                            | What fidelity is needed to deliver the intended experience consistently?                                                                           |

Prioritize related groups rather than treating every variable as an independent project. For example, the nutrition and general health reviews establish the intended benefits of eating well; the injury and medical review establishes that existing treatment and recovery mechanics should be preserved while integrating the agreed benefits. Disease-specific resistance and recovery details remain implementation dependencies. The fatigue, sleep, and stamina reviews establish a single sleep requirement, a benefit-oriented rest model, and targeted changes to physical recovery and Athletics. The morale, focus, and skill rust review establishes preservation of morale and focus, targeted integration with other survival changes, and permanent removal of skill rust. The injury and pain review preserves the existing system and keeps chronic pain disabled. The substance review preserves existing drug, addiction, and overdose mechanics while adapting dependencies on fatigue and negative health. The environmental exposure and clothing reviews preserve their existing mechanics, with building heating and cooling deferred to infrastructure and existing encumbrance reduction accounted for in Athletics balancing. Review food preservation, agriculture, and animal husbandry next. Defer broader advancement changes to a dedicated character progression review. Selective food effects on stamina or sleep remain a working direction, not an approved expansion of the stamina system.

## 14. Review and verification

For each substantive system change, verify both the implementation and its gameplay consequences.

- Can a player meeting the ordinary baseline function normally without optional optimization?
- Does investing in better resources or capabilities produce a recognizable benefit?
- Are adverse conditions tied to understandable causes and choices?
- Has routine input burden increased or decreased?
- Do related skills, traits, mutations, CBMs, items, and services still have meaningful roles?
- Do effects remain understandable through the existing interface?
- Does the system remain coherent across early, established, and advanced play?
- Are active and off-screen behavior sufficiently consistent for the intended experience?
- Have obsolete data, options, descriptions, and default-mod workarounds been addressed where applicable?

Use targeted automated tests to verify calculations, transitions, and interactions. Use focused browser playtests to evaluate how often the player must respond to the mechanic and whether the resulting choices are worthwhile. Correct mechanics alone do not establish good gameplay.

## 15. Maintaining this guide

Update this document as each system is reviewed. Record agreed gameplay principles and cross-system decisions here. Keep detailed implementation plans and balancing tables in the relevant system-specific documents when they become necessary.

Distinguish adopted decisions from working directions and unresolved questions. Do not treat illustrative examples or review agenda entries as authorization to implement new features.

The aim is a game in which survival creates motivation and preparation creates advantages, while simulation complexity remains proportional to the gameplay it delivers.
