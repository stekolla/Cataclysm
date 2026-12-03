# Food and drug counters

The `vitamin` JSON type defines non-caloric counters, including toxins and dietary classifications.
Characters do not track dietary micronutrient requirements. To add a counter to a food or drug, use
its `vitamins` field with pairs of counter IDs and amounts, such as `[ [ "mutant_toxin", 25 ] ]`.

```json
{
  "id": "mutant_toxin",
  "type": "vitamin",
  "vit_type": "toxin",
  "name": "Mutagenic toxins",
  "excess": "toxin_buildup",
  "min": 0,
  "max": 1100,
  "rate": "12 m",
  "disease_excess": [ [ 251, 500 ], [ 501, 750 ], [ 751, 1000 ], [ 1001, 1100 ] ]
}
```

| Field                       | Meaning                                                                                                                     |
| --------------------------- | --------------------------------------------------------------------------------------------------------------------------- |
| `id`                        | Required counter ID.                                                                                                        |
| `type`                      | Must be `vitamin`.                                                                                                          |
| `vit_type`                  | Use `toxin` for a toxic ingredient, `drug` for a drug, or `counter` for other uses such as [allergens](allergies.md).       |
| `name`                      | Label shown under **Other contents** in item information.                                                                   |
| `min`, `max`                | Lowest and highest amounts the character can have.                                                                          |
| `rate`                      | Time it takes to lose one unit.                                                                                             |
| `deficiency`, `excess`      | Effect IDs for low and high levels, respectively. The counter type alone does not apply an effect.                          |
| `disease`, `disease_excess` | Low and high thresholds, respectively. Each pair marks the start and end of an intensity tier for the corresponding effect. |
| `flags`                     | Use `NO_DISPLAY` to hide the counter in item information.                                                                   |
