# The licence of the Unreal game

Copyright the Big Splash Golf authors.

This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the
MPL was not distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.

That notice covers every file in this folder (`unreal/`) and the folders under it, except those listed
below. The licence's text is in [LICENSE](LICENSE). The "Incompatible With Secondary Licenses" notice
(its Exhibit B) is not used here.

In short (the licence is what counts): you can use, change, share and sell it. If you share a version,
these files and your changes to them stay open under the MPL. Files of your own that contain none of
this code can have any licence.

## Not covered

- **Other people's code and assets** keep their own licences: see [NOTICE.md](../NOTICE.md) and
  [release/NOTICE.md](release/NOTICE.md). The golf ball physics in `OTGBallPhysics` is ported from
  OpenFairwayPhysics, the Mevo+ protocol in `OTGLaunchMonitor` from ironsight, and the water splash
  (`OTGSplash`, `OTGNiagaraTools`, `make_splash.py`) from uopengolf, all MIT: keep their notices.
- **Unreal Engine** and packs from Fab: their own terms. They aren't in this repository.

## The rest of the repository

The course helper and web version (everything outside `unreal/`) is under the GNU GPL v3 or later
([LICENSE](../LICENSE)). The game runs the helper as a separate program.

Versions released before this change stay available under the GPL v3 they came with.
