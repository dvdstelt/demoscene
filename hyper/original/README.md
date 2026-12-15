# The original Hyperventilation release

This folder holds the original release of *Hyperventilation* by Byterapers Inc (Remedy '98, 2nd in the PC demo competition), as it is in [`b-hyper.zip`](https://files.scene.org/view/demos/groups/byterapers/pc/b-hyper.zip) in Byterapers' folder on scene.org. The remake reads its files from here at run time, and the release downloads include them. They belong to their authors ([NOTICE.md](../../NOTICE.md)); the repository's license does not cover them.

| file | bytes | sha256 |
|---|---|---|
| `HYPER.exe` | 276,269 | `799e15aa01a58538415001e4be383c7c759b2d1aecce8690801c2822e3dc1c79` |
| `Hyper.dat` | 3,342,147 | `9951413c6becf2ad865e5c41124aaae7b92bad88d2fb27522b5d259b1750969d` |
| `Hypermmx.xm` | 1,009,022 | `5430d45587a445374bf2ccb837388e008bc3ab0a26c41d45aa03f747715991d2` |
| `hyper.nfo` | 7,805 | `79d9eaf01fc6b648688409d8efecde27ff760686f5770e794afc7fc3817a4cfd` |
| `File_id.diz` | 69 | `f6549e4a88483fb0ac1ce171c71388ba205011bf445611122f83e8c9801d7a7f` |

The remake reads `HYPER.exe` (the program), `Hyper.dat` (the pictures, textures and 3D scenes) and `Hypermmx.xm` (the music). `hyper.nfo` holds the credits and the group's history, `File_id.diz` the title. The zip (3,875,315 bytes, sha256 `6b11bf31a04e10ba4f0b93d9132ed6ab90a312f0ee724be6f658fcc6f2035639`) holds these five files and no `scene.org` banner file, only scene.org's zip comment. The names keep their letter case as in the zip; DOS opened them in any case, and the remake finds them in any case too.

The remake unpacks `HYPER.exe` at start-up and checks the unpacked program by hash, so it needs this exact release.
