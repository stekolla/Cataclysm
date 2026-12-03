# Survival and Simulation Design

## Purpose

Fault Lines is a survival RPG. Survival should give the player reasons to explore, acquire resources, develop capabilities, seek out other people, and prepare for difficult situations. The simulation should make the world responsive and support meaningful interactions between gameplay systems.

Survival is not an end in itself. Once a character has secured reliable food, water, shelter, and equipment, the game should allow them to pursue more ambitious goals. Maintaining basic survival should become easier as a reward for progression, not an obligation that grows to occupy an increasing share of play.

## Design principles

### Start with the player experience, not the simulation

Food gives the player a reason to find supplies, plan expeditions, learn to cook, and establish reliable sources of nourishment. It does not follow that the game needs to simulate individual vitamins, digestive organs, or body fat to accomplish those things. Realism is useful when it helps players understand the world or makes a choice more interesting.

### Meet basic needs; reward going beyond them

- **Unmet baseline:** Running out of food or water threatens survival.
- **Adequate baseline:** Enough ordinary food, water, and sleep supports normal functioning. The player does not need to optimize every aspect of survival to avoid penalties.
- **Improved condition:** Better meals, comfortable accommodations, and specialized equipment offer advantages. A character does not need to suffer a vitamin deficiency to make vitamins useful.

An optional benefit becomes a maintenance obligation if ordinary encounters or recovery rates assume the player always has it. That does not make injuries, hostile environments, contamination, or combat exertion optional. Those hazards still have consequences of their own.

### Progress should reduce routine survival burden

Early in a playthrough, acquiring basic resources can be a substantial challenge. As the player develops skills, accumulates equipment, establishes a base, or gains access to settlements, reliable survival should become a realistic accomplishment.

Improved quality, convenience, portability, reliability, and optional benefits can keep resources relevant after their basic acquisition is no longer difficult. Choosing whether to carry more food, bring better protective clothing, or delay an expedition is a decision. Repeatedly opening a menu to consume a routine item is generally not.

### Make consequences understandable

A player should be able to tell what condition they are in, why it matters, and what they can do about it. A few distinct conditions do more for that understanding than overlapping meters. Exact values can help with planning and comparing equipment, but routine decisions should not require reconstructing internal formulas.

### Preserve valuable relationships between systems

- Food spoilage gives refrigeration, electricity, preservation, and storage a purpose.
- Environmental exposure gives clothing, shelter, and seasonal preparation a purpose.
- Injuries give medicine, recovery, and healthcare services a purpose.
- Equipment maintenance gives tools, repair skills, parts, and specialist merchants a purpose.

Simplification can preserve these decisions without keeping every underlying variable. Different skills, traits, mutations, bionics, and settlement services can meet the same basic need in different ways.

## Food and nutrition

### Energy and hydration

Food adds effective calories directly to a single capped reserve. Metabolism draws down the reserve over game time, and hunger reflects remaining energy. There is no separate pool of calories waiting for digestion. Vomiting within an in-game hour of eating can remove up to 500 calories; repeated vomiting does not charge the same recent meal again. Calorie intake does not drive changes in body composition.

Thirst is separate. Food and drinks can hydrate the survivor, and water quality still matters. Metabolism and dietary compatibility differ with character traits, mutations, and bionics. Ordinary NPCs do not depend on the player for routine meals or drinks.

### Food quality and hazards

Calories, hydration, enjoyment, and general health are distinct. A prepared dish can supply its own calories, morale, or health benefits; special health bonuses on ingredients do not automatically carry over. Eating at a table can improve morale, but there is no table-related penalty for eating away from one. A meal worth preparing at home is not necessarily the best choice for an expedition, where shelf life and portability matter.

The game does not track dietary micronutrient requirements or deficiencies. Generic vitamins give an optional general health bonus instead. Food classification, allergens, spoilage, contamination, and toxins remain relevant even when the survivor is adequately fed.

## General health

General health represents the character's capacity to recover from injuries and resist or recover from some illnesses. It is distinct from body-part HP, stamina, fatigue, and morale. Health ranges from 0 to 100. Zero means normal recovery, not illness. Positive gains apply directly and fade toward zero at 10 points per day. There is no separate health target.

Some prepared meals and supplements raise health. Multivitamins and gummy vitamins share one daily cooldown. A powered Leukocyte Breeder maintains a health floor. Ordinary food and adequate basic survival do not require the player to maintain elevated health.

### Healing and disease

Health improves positive resting and medical healing without raising maximum HP or combat stats. Disease benefits depend on the route:

- **Contaminated food:** Health can reduce non-guaranteed exposure and shorten the symptom countdown for eligible conditions. It does not prevent guaranteed exposure or change the separate hazards from direct poisoning and rotten food.
- **Fungal spores:** Health reduces the existing infection chance. It does not change fungal immunity or speed recovery from established fungal disease.
- **Bite wounds and wound infections:** Health can improve some onset, worsening, and recovery rolls. The wound's own progression and guaranteed treatments still apply.

Specific hazards still cause harm without lowering general health below zero. Good health is an advantage, not a substitute for treatment or protection.

## Fatigue, sleep, and rest

### What builds fatigue

Actual fatigue is the accumulated need for sleep. It rises while awake and falls during sleep. The default rates are one point per five awake minutes and two points recovered per five sleeping minutes, before modifiers. There is no separate sleep-deprivation meter. Ordinary NPC fatigue stops at Tired rather than creating a companion sleep schedule for the player to manage.

### What masks fatigue

Temporary alertness and sedation change perceived fatigue, not actual fatigue. The ordinary performance thresholds use perceived fatigue. Alertness loses effectiveness past actual Exhausted and cannot prevent forced sleep at Extreme.

| Condition  |    Threshold | Effect                                                                               |
| ---------- | -----------: | ------------------------------------------------------------------------------------ |
| Tired      |          192 | No fatigue penalty to focus, action speed, or stamina recovery                       |
| Dead Tired |          384 | Focus equilibrium capped at 80; stamina recovery at 75%                              |
| Exhausted  |          576 | Focus equilibrium capped at 40; action speed reduced by 10%; stamina recovery at 50% |
| Extreme    | 1,000 actual | Forced sleep; focus equilibrium capped at 20; stamina recovery at 50%                |

### What good sleep earns

Safe floor sleep reduces fatigue at the normal rate. Slightly Comfortable, Comfortable, and Very Comfortable conditions add 10%, 20%, and 30% of baseline recovery, respectively. Bedding, vehicle beds, and sheltered accommodations can help a survivor recover sooner. Pain, cold, nearby threats, and stimulants can still make sleeping difficult.

Getting to sleep and recovering once asleep are different. Sedatives can help with sleep initiation. Active melatonin adds 20% of baseline fatigue recovery while asleep, and active Synaptic Regeneration adds 100%.

**Well Rested** rewards a sleep session that recovers enough fatigue under comfortable conditions. On waking:

- Actual fatigue is at most 48.
- The session recovered at least half the fatigue the survivor would normally accrue in 16 awake hours, or 96 points at the default rate.
- At least three quarters of the session's fatigue recovery took place in Slightly Comfortable or better conditions.

A short nap in a bed may not recover enough fatigue; a full night on a bare floor can meet the basic sleep need without earning the bonus. Recovery during forced sleep, narcosis, or hibernation does not count toward the reward.

Well Rested grants +10 morale and improves ordinary stamina recovery for up to 12 in-game hours. It does not stack and ends at actual Dead Tired even if temporary alertness masks the fatigue. The effect grants neither general health nor direct skill experience.

## Stamina and physical exertion

### Spending and recovery

Stamina represents short-term physical exertion, distinct from fatigue (the need for sleep) and general health (recovery from injury and illness). Low stamina affects the ability to run and can impair melee and dodging. Carried weight, encumbrance, and weapon-specific efficiency still matter.

Fatigue and Well Rested scale recovery, not maximum stamina. Normal and Tired survivors recover at the ordinary rate. The fatigue penalties above and the Well Rested multiplier of 1.25 apply after the normal contributions from mouth encumbrance, stimulation, mutations, and the powered Respirator. The Respirator still uses power; it does not bypass exhaustion. Direct stamina grants and drains are not ordinary regeneration.

### Athletics

Each Athletics level through 10 adds 5% stamina capacity after existing capacity modifiers and reduces eligible expenditure by 2.5%. Raising capacity does not refill the reserve, and lowering the maximum clamps it. At level 6 this gives 130% of untrained capacity and 85% of untrained eligible cost, apart from the indirect benefit of reduced encumbrance.

Eligible exertion earns about one practice point per 100 stamina of cost before the Athletics discount, limited by available stamina. Walking and melee can award practice; forced drains, recovery, empty-pool attempts, and refunded follow-up attacks do not. Fixed-cost vaulting and furniture dragging keep their separate costs.

The ordinary skill curve and training speed still apply. The practice rate describes the reward for exertion, not how long it takes to reach a given level. Time to progress past level 6 in ordinary play remains unmeasured.

## Morale, focus, and skill retention

Morale aggregates positive and negative effects from food, comfort, entertainment, social interaction, personality, environmental conditions, and significant experiences. Individual effects have durations and caps, and the aggregation applies diminishing returns to stacking. Morale influences focus equilibrium, alongside pain and fatigue. Low morale can restrict reading and crafting.

Focus affects learning and declines with practice for most skills. Athletics and Driving neither depend on it nor consume it. The Memory Coprocessor adds 15 effective focus while active and sufficiently powered. It does not refill the focus pool or benefit focus-exempt skills.

Skills and experience do not decay from inactivity. Injuries and other temporary conditions can still impair performance without taking away acquired skill.

## Injuries, pain, and medical treatment

Localized HP, acute pain, bleeding, wound infections, and broken limbs give combat and exploration consequences beyond the immediate risk of death. Injury location affects functionality and makes armor coverage meaningful. Pain can temporarily impair a character independently of remaining HP; painkillers reduce perceived pain without repairing the injury. Chronic injury-based minimum pain is disabled.

Bandaging and disinfection provide distinct healing-over-time benefits, with effectiveness influenced by supplies and First Aid. Splints support broken limb recovery, and antibiotics address infections.

Rest, general health, and treatment have distinct roles: rest supplies the conditions for recovery, health improves eligible recovery, and treatment addresses the wound. Rest can support healing during suitable sedentary activities such as reading, not only while asleep.

## Drugs, addiction, and stimulants

Stimulation, sedation, pain relief, intoxication, and addiction are distinct. One substance can affect several of them. A stimulant can change stamina regeneration through stimulation as well as affecting perceived fatigue; neither effect replaces sleep. Some sedatives help the survivor fall asleep without adding actual fatigue.

Addiction tracks dependency intensity and satiation by substance category. Withdrawal symptoms and recovery through abstinence remain separate from intoxication and overdose. These adverse effects do not require a generic negative health score.

## Temperature, wetness, and environmental exposure

Temperature and wetness vary by body part. Temperature accounts for ambient conditions, clothing warmth, wind resistance, sunlight, shelter, heat sources, bedding, immersion, mutations, and climate control. Wetness depends on precipitation, immersion, protective equipment, and water tolerance.

Exposure gives the player reasons to adapt clothing, shelter, and expedition plans to the season. Cold can interfere with sleep, and dangerous exposure can cause injury. Bedding and clothing can help with both warmth and rest, but warmth and sleep comfort are not the same property.

## Clothing, layering, and encumbrance

Clothing and armor provide different combinations of protection, coverage, warmth, environmental resistance, and storage. Fit, layering, and carried contents affect encumbrance. Where the encumbrance falls matters: mouth encumbrance slows stamina recovery, while encumbrance on other body parts can affect movement, aiming, or melee.

Athletics reduces calculated encumbrance by one point per level on each body part, to a minimum of zero. That benefit is separate from the direct stamina capacity and cost changes. Different loadouts can therefore give different practical endurance at the same Athletics level.
