# allergies

## Basic Info

Allergens use [non-caloric counters](vitamin.md) so recipes can inherit them from ingredients.
Unless an item has `NUTRIENT_OVERRIDE`, a crafted food uses the allergens in its actual ingredients.
Naturally spawned foods use the counters defined for the item and its materials.

If a food item has veggy allergens in it, a carnivore will be unable to eat it. Vice versa for an
herbivore and something with meat allergens.

## Current 'allergens':

- `"egg_allergen"`
- `"fruit_allergen"`
- `"human_flesh_vitamin"` (This one is a special case, as it's instead used for morale maluses /
  boons due to Cannibalism)
- `"junk_allergen"`
- `"meat_allergen"`
- `"milk_allergen"`
- `"nut_allergen"`
- `"veggy_allergen"`
- `"wheat_allergen"` (Actually just general bread / baked goods)

## Current dietary restrictions:

Full bans:

- Carnivore: veggy_allergen, fruit_allergen, wheat_allergen, nut_allergen
- Herbivore / Ruminant: meat_allergen, egg_allergen Dislikes:
- Vegetarian
- Anti-plant
- Lactose intolerance
- Fruit intolerance
- Junkfood intolerance
- Grain intolerance
