# Working on the moisture-node firmware

Work from the current checkout. Verify behavior against its application source and configuration. Update the relevant document in the same change when a firmware contract changes.

- Read [product intent](docs/prd.md) and [requirements](docs/requirements.md). **Current** describes the implementation, **Agreed** records an accepted requirement, and **Open** identifies an unresolved decision.
- Use GitHub Issues for future feature specs, acceptance criteria, and bug fixes.
- Start at the [firmware diagram](docs/system-diagram.md) to identify the owning module. Edit application code under `firmware/`. West manages downloaded dependencies under `deps/`.
- Before changing sampling or calibration, trace both callers of the shared capture circuit. For wire changes, check the [protocol](docs/protocol.md) and matching collector parser.
- Use the existing scripts from the checkout root. On a configured Linux host run `bash scripts/linux/build.sh` and check its UF2 and memory report. The [development guide](docs/development.md) covers Windows, proposed tests, and hardware checks.
- Keep routine verification local. Flashing, changing calibration, and provisioning a Thread network are separate operator actions.

## Workflow and journal

- Create the GitHub issue before its feature branch. Get explicit permission for each merge and push.
- Keep investigation details in the issue. For a milestone, follow the template in [debugging.md](debugging.md) and aim for under 100 words. Distinguish evidence from hypotheses and link useful visuals.
- Skip routine attempts. Read only relevant chapters and leave the archived logs unchanged.
