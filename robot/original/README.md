# The original You Am I You Am The Robot release

This folder holds the original release of *You Am I You Am The Robot* by Orange (The Gathering 1996, 64k intro, final version), as it is in [`korso100.zip`](https://files.scene.org/view/parties/1996/gathering96/in64/korso100.zip) in The Gathering '96 folder on scene.org. The remake reads its files from here at run time, and the release downloads include them. They belong to their authors ([NOTICE.md](../../NOTICE.md)); the repository's license does not cover them.

| file | bytes | sha256 |
|---|---|---|
| `RELIGION.EXE` | 63,822 | `6b7b7b202f31631c939ae1483e3ff6e2d94b9887d72c440f58030141cb9cdfe3` |
| `INFO` | 666 | `61872a7b31dbba1f65ca172dcaf2cf263493043df3148fd5c18d391c9b45afc5` |
| `FILE_ID.DIZ` | 97 | `0497fdb790316019165518f9fdcfc35a1f974344f4f2da8e0e23a35b2916a776` |

The remake reads `RELIGION.EXE`. `INFO` holds the credits and the requirements, `FILE_ID.DIZ` the title. The same folder on scene.org has the release a second time as `ora_reli.zip`, and Orange's own folder has it as [`demos/groups/orange/korso100.zip`](https://files.scene.org/view/demos/groups/orange/korso100.zip) (with scene.org's banner); all three hold these three files byte for byte (`ora_reli.zip` with a later date on `FILE_ID.DIZ`).

The remake unpacks `RELIGION.EXE` at start-up and checks the unpacked program by hash, so it needs this exact release.
