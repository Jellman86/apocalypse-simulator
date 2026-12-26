# Fluid simulation plan

Goal: for large impacts, replace formulas that drive the picture with a real fluid simulation. The crater,
splash, shock wave and debris must come out of the motion. The user can change the impact point, size and
speed and watch the result.

| # | Part | Files | Done when |
|---|---|---|---|
| 1 | Rock solver: 3D SPH, Tillotson rock, crust over mantle, gravity to Earth's centre | `ImpactCore/Fluid.*` | Still crust stays still. Energy drift is under 2% of the impact energy. Shocks match the Hugoniot relations. The cavity agrees with the scaling law within its quoted range. |
| 2 | Surface: a mesh of the fluid, with temperature and original map position at each point | `ImpactCore/FluidSurface.*` | A flat crust gives a flat surface; an isolated ball gives a closed one |
| 3 | Air: blast around the globe, and debris heating the sky as it falls back | `ImpactCore/Air.*` | Conserves mass and energy, matches a known blast solution and the published global heat pulse |
| 4 | Controls: click the globe to choose the impact point; size, speed, angle and heading | `Impactor/ImpactMode.*`, `ImpactPanel.*` | An automated run drives each control and checks the result |
| 5 | Picture: solver runs in the background, the view plays it back as it is computed | `Impactor/ImpactScene.*` | Any change restarts the simulation, and the view stays responsive |
| 6 | Report and docs: exports from the fluid run, limits stated | `Report.*`, `Docs/PHYSICS.md` | Resolution and measured errors are in the report |

Limits accepted from the start:

- Rock has no strength, so this is for impacts large enough that gravity dominates. Smaller impacts keep the
  scaling-law model.
- Particles are a sixth to a tenth of the asteroid's diameter. Large features are meaningful; fine ones are not.
- The air is only 8 km deep, thinner than one particle, so it is a separate layer driven by the rock.
