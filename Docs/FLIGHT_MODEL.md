# Flight model

Current source model: 0.1.0-alpha.11. Chaos integrates the rigid bodies. Guidance commands bounded actuators; presentation reads their resulting physical state. Starship becomes an independent physical body at separation. The default return near 97 km is an estimated scenario, not a telemetry replay.

## Vehicle generation

The simulator models Super Heavy Block 3 (V3): the `Superheavy-V3` reference mesh,
33 Raptor 3 engines, three grid fins in a 90/90/180 arrangement, an integrated
hot-staging interstage and five-engine hot staging. Published values used as-is:
3,650 t booster propellant, 250 tf Raptor 3 sea-level thrust, 330 s / 350 s
sea-level / vacuum specific impulse
([Super Heavy](https://en.wikipedia.org/wiki/SpaceX_Super_Heavy),
[Raptor](https://en.wikipedia.org/wiki/SpaceX_Raptor)). Dry mass, tank geometry,
aerodynamic coefficients, Starship mass and thrust, actuator limits and reserves
are estimates and are labelled as such in `SuperHeavyRecoveryProfile`.

Lower boostback reserves were evaluated: 330-360 t return with 25-95 t of propellant
and a lower 115-150 kPa return dynamic pressure, but some crosswind approaches then
exceed the capture acceptance limits (slow-approach time or support drift) at one or
more control cadences. The 400 t default is retained until terminal guidance is
robust to the lighter landing mass.

## Configuration and units

`DA_RecoveryMission` configures the mission in metres, kilograms, seconds and newtons. The Unreal boundary converts position/force to centimetre units and inertia/torque to squared units. Spherical altitude, radial gravity and local vertical use the geographic Earth. The atmospheric layers have their own standard geopotential reference radius; that is not a second rendered Earth radius.

`RecoveryAtmosphere` implements seven layers of the [US Standard Atmosphere 1976](https://ntrs.nasa.gov/api/citations/20050207438/downloads/20050207438.pdf) through approximately 86 km geometric altitude, followed by a simplified continuation. Dynamic pressure is `0.5 × density × air-relative speed²`. Atmospheric rotation is not yet modelled. Public sources do not supply complete Super Heavy aerodynamic, tank/inertia, engine-transient or GNC data; unavailable parameters remain configurable estimates.

## Navigation

Guidance reads an onboard estimate, not solver position and velocity.
`RecoveryNavigationFilter` integrates accelerometer specific force (the solver
body's actual non-gravitational acceleration, contacts included, plus a constant
bias and white noise) and corrects it with GNSS position/velocity fixes through
one two-state Kalman filter per world axis. Defaults describe an RTK-aided
inertial system: 10 Hz fixes, 3 cm horizontal / 5 cm vertical / 2 cm/s
velocity noise, 0.02 m/s²/√Hz accelerometer noise and 3 mm/s² bias. These are
estimates, configurable under *Navigation* in the mission profile and seeded for
reproducible runs. Attitude and angular rate remain solver truth; gyro,
star-tracker, lever-arm, GNSS outage and latency errors are not modelled. Reports
record peak and final estimation error and the CSV records it per sample.

Guidance flies the nominal profile and corrects it online from the accelerometer
(`RecoveryModelEstimation`). From liftoff, the residual between measured body
aerodynamic acceleration (specific force minus engine, jet, fin, vent and staging
loads) and the nominal aerodynamic model is solved for a surface-wind correction;
the wind's altitude profile shape is assumed known. After separation, powered flight
estimates a booster mass bias and unpowered coast/entry estimates a body-drag scale.
All predictors (ballistic impact, ignition, terminal planner) then use the corrected
wind, mass and drag. Normal-force, fin-lift, thrust-direction and density errors are
not estimated, and engine and jet loads are treated as measured.

## Engines and attitude control

`RecoveryPropulsion.cpp` resolves the 33 actual Blueprint engine mounts into a shared geometry registry once. Each engine applies force at its mount. Gimbal deflection preserves thrust magnitude and obeys configured travel, slew rate and response time. Lateral-force allocation produces pitch, yaw and roll through engine lever arms. There is no additional direct engine roll torque. Saturation can prevent a requested attitude from being achieved.

Startup/throttle response uses bounded first-order response; shutdown closes over a finite interval. Specific impulse varies between configured sea-level and vacuum values. These estimates are not measured Raptor performance curves. Delivered impulse is limited by remaining fuel, including the final fraction of a timestep. Consumption follows `mass flow = thrust / (specific impulse × standard gravity)`, consistent with the [specific impulse definition](https://www.grc.nasa.gov/www/BGH/specimp.html).

`RecoveryPropulsionModel` integrates booster valve impulse analytically over each
held-command interval. Endpoint thrust drives artwork; step impulse determines
the mean mechanical force and fuel consumption. The value-only engine-bank
model has no Unreal object access. `RecoveryDynamicsModel` evaluates the booster
engine bank, attitude loop, RCS, grid fins, conditioning flow and mass properties
at every fixed 120 Hz Chaos step through `RecoveryPhysicsComponent`.
`RecoveryGuidanceModel` evaluates navigation, ballistic prediction and flight
commands in that same callback. `RecoveryUpperStageModel` integrates Starship
propulsion, fuel and passive loads on the same clock. A post-solve observer reads
fitting/rail manifolds directly; support does not depend on game-frame hit events.
Ground sequencing, operator commands and proxy allocation
still involve game frames. The fixed physics clock does not imply a fully independent ground-system scheduler.

Landing-burn ignition keeps a 150 m altitude margin beyond the predicted stopping
distance. Seeded dispersion campaigns with in-flight model estimation compared 80,
150, 200 and 300 m: too late an ignition leaves the terminal planner infeasible,
while an early one stretches the burn and the slow approach beyond the acceptance
limits. 150 m gave the highest acceptance rate. Rerun the campaign when ignition,
estimation or terminal guidance changes.

Landing guidance uses separate switch-down/switch-up thresholds for the three- and thirteen-engine groups. This prevents consecutive-frame command chatter near one thrust threshold. It does not add thrust or constrain the body. Hardware restart counts, settling requirements and minimum stable operating duration still need a calibrated model.

Terminal descent follows a retained, sampled quintic reference with an optional
sixth-order crossrange correction, aerodynamic
inversion, valve anticipation and an angular-rate demand to the physical moment
controller. Fitting load transfer holds the current rail command and waits for
linear/angular settling before declaring support secured. While holding within
5 m of the rails, a bounded integral of the measured across-rail fitting offset
(gain 0.008 s⁻³, at most 0.1 m/s²) removes the steady offset an unmodelled side
force leaves under proportional feedback; it is not used during the approach. This remains an
estimated point-mass planner, not an optimal six-degree-of-freedom solver.

Boostback and entry now reserve braking distance ahead of the arm opening,
with an estimated upwind allowance. Candidate trajectories and the actual
recovering body must stay in front of the mast and inside the final approach
corridor.
These conditions constrain the guidance plan and mission success criteria;
they do not constrain or reposition the physical body.

Reaction control uses six estimated pod locations, each representing two opposing one-way ports. The allocator closes the existing valve before reversing and applies forces at their locations. Valve response, maximum force and a separate gas supply bound authority. The six displayed pods are simplified artwork; detailed paired-nozzle geometry remains unfinished.

The controller uses current analytical inertia and includes the gyroscopic term. Chaos gyroscopic torque is enabled. Passive body/grid-fin aerodynamic loads remain after engine shutdown and contact; generic rigid-body damping is zero. Fin lift and body drag remain simplified coefficient models. Local angular airflow, transonic tables, pressure-centre motion and aeroelasticity are still work items.

## Mass, tanks and ground conditioning

`RecoveryMassProperties` combines axial shell/tank parts with the parallel-axis theorem. LOX and methane draw down at a configured mixture ratio: fill height, centre of mass and inertia change with remaining mass. Dry structure, reaction gas and attached upper stage contribute separately. Tank positions, liquid densities and dry structure distribution are estimates. This quasi-static distribution model does not solve internal flow, ullage pressure, settling or slosh.

The prelaunch stack is a live body retained by an explicit mount constraint with estimated break limits and no projection. Ignition precedes release; release requires a countdown threshold and sufficient thrust. This represents physical hold-down hardware. Detailed visible clamp mechanisms remain unfinished. No hold-down constraint exists during free flight or catch.

`RecoveryGroundSystems` publishes ground-supply and deluge commands. The solver
model integrates two conditioning vents with bounded valve response, propellant loss and small reaction forces. Connected ground supply replaces vented mass; disconnect ends replenishment and valves close. The tracked balance is:

`initial propellant + ground supply = remaining propellant + main-engine consumption + vented propellant`.

The vapor renderer reads actual conditioning flow. Its condensation, transport and dilution are approximate visual models, not a thermodynamic tank or multiphase CFD solver.

## Stage separation

Separation follows the published Block 3 hot-staging sequence: at MECO the booster
keeps five inner engines lit (the three centre engines and one opposed inner-ring
pair) while the attached upper stage ignites. Its thrust acts on the rigid stack
through the interstage interface and its burned propellant leaves the stack mass.
The mechanical release waits until upper-stage thrust reaches 60 % of rated
thrust; the five booster engines then close over their normal shutdown interval.
After release an estimated exhaust load (25 % of upper-stage thrust, decaying over
15 m of axial gap, none beyond 80 m) pushes on the booster's vented interstage.
That fraction and decay length are estimates, not plume CFD or measured data.

The attached upper stage contributes to stack mass properties. `RecoveryStageDynamics` allocates the independent Starship proxy. The physics callback initializes both bodies atomically from the same live rigid-stack state, using `RecoverySeparation` to transport velocity to each new mass centre. The split preserves orientation and angular velocity; interpolated artwork never supplies its initial kinematics. This changes one rigid assembly into two bodies; it is not a guidance correction. There is no scripted separation kick or prescribed subsequent trajectory; relative motion comes from upper-stage thrust and the plume load.

Linear and angular momentum mismatches are recorded before subsequent engine integration. Starship then experiences its own gravity, approximate aerodynamics, six engine forces and fuel consumption. Its renderer and six exhaust plumes follow that independent body. Uniform axial inertia and symmetric fixed thrust directions remain approximations. Orbital guidance, distinct vacuum/sea-level performance, plume thermal effects and detailed Starship tank modelling remain unfinished.

## Recovery and contact

1. Condition the stack, ignite 33 engines and release launch hardware.
2. Ascend, shut down, separate and command a return attitude.
3. Perform boostback on 13 engines using an updated ballistic impact estimate.
4. Coast unpowered and descend, transitioning reaction jets to grid fins.
5. Ignite landing engines from descent energy and available thrust.
6. Approach through the tower opening with a position/heading/tilt target corridor.
7. Shut down on acceptable fitting support contact and settle on the rails under gravity.

The corridor changes guidance demands, not vehicle pose. The controller can fail. Trajectory timing and dynamic pressure still need calibration; a successful catch alone does not validate them.

Measured catch fittings sit approximately at `(±4.99, 0.0079, 62.7978)` metres from the booster base. Required heading is 90° relative to the tower. Launch and catch share an axis 24 m in front of the tower.

Two fitting collision boxes are welded into the booster body. Arm and rail colliders obstruct it. A slow, correctly aligned first support contact shuts off engine and attitude commands; residual thrust follows finite valve closure. Capture requires both supports to settle, followed by eight seconds of passive support. There is no pose snap, velocity reset, active holding force or added catch constraint. Incorrect alignment and lateral impacts remain collisions.

The mast remains static. Tower arms use torque-driven hinges; rails include springs, damping, travel limits and overload failure. Hardware parameters are estimates and the carriage is an ideal fixed bearing, not a complete structural model.

## Marine contact

The booster receives distributed buoyancy and dissipative drag from 80 quadrature
cells approximating a sealed hull. Water contact cuts propulsion and ends tower
recovery, while Chaos continues integrating the hull without water-position clamps.
`Content/Starbase/Data/Water/Surface.bin` supplies immutable geographic water
classification. The model uses mean sea level; breakup, flooding and individual
wave forces are not represented. Independent upper-stage marine behavior is not
covered by this booster model.

## Verification and code boundary

The same force/mass model runs without rendering. Unit checks cover the final-fuel impulse budget, engine moment allocation and separation mass/first-moment/inertia consistency. Flight reports include actuator limits, separate ascent and post-separation maximum dynamic pressure, peak return aerodynamic deceleration, separation momentum errors, ground-supply balance and passive catch results. Integration tests vary scenario and timestep; see [validation evidence](VALIDATION.md).

Only initialization/reset, scenario fixtures and separation initial-state transport may set physical state directly. Presentation may set decorative meshes, camera transforms and Blueprint actuator artwork. It does not command the flight body. The [NASA POST2 architecture](https://www.nasa.gov/post2/overview/) and [NESC two-stage check cases](https://nescacademy.nasa.gov/flightsim/2015/bodies) are methodological references; this project has not completed their independent validation suite.
