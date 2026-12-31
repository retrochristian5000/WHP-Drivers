# Patches for vmhal9x

`./build win98se-display-build` applies these, in number order, to a copy of
the pinned source. `third_party/vmhal9x` itself is never changed. A patch that
no longer applies exactly stops the build.

| Patch | Fixes |
| --- | --- |
| `0001-direct3d-claims.patch` | 2D-only build that never reports Direct3D hardware; the `ddi` setting read as yes or no |
| `0002-directdraw-picture.patch` | Fills, copies, scrolling, stretching, mirroring, color keys, screen locking |

`tests/win9x-ddraw-hal.c` covers them. vmhal9x is MIT licensed; so are these
changes. See [DirectX support](../../documentation/directx.md).
