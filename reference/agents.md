# Coding agents in game engines

- [GameEngineBench](https://arxiv.org/abs/2607.03525) [A]: 110 Unreal C++ tasks. Best
  46.4% on the first try. "Compilation and shallow verification overestimate agents'
  ability". Hidden tests inspect runtime state after the agent finishes.
- [GameCraft-Bench](https://www.alphaxiv.org/abs/2606.17861) [P, preprint]: 140 Godot
  tasks. Best weighted score 41.46%. Core mechanics 55.34, functional visuals 42.78,
  art and presentation 36.86. Uses replayed input and sampled frames.
- [GameLogicBench](https://arxiv.org/abs/2609.21562) [A]: rules checked every tick, with
  seeded variations. Best 52.78%. Most failed work runs but behaves incorrectly.
  Without mutant validation, incorrect submissions passed.

No ablation was found proving which interface design helps most.
