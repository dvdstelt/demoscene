# Checks of the shared 3D engine

- `sharedmap.py`: finds the library's routines in every part by comparing the functions' instructions; prints the table in NOTES.md.
- `tables.py`: compares the closed forms of the sine, perspective and squares tables with the data of every part.
- `engine.py [FRAME ...]`: the engine in Python, integers as in the program: transforms, projects, environment-maps, sorts and fills part 03's object scene from the part's image, and compares its frames with the capture (`dump/full.*`). Frame 430 differs in 49 of 22,194 drawn pixels, frame 300 in 1,196 of 17,369 (most of them whole texels on the plate's flat face).
