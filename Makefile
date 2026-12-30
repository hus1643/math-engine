CC = gcc

CFLAGS = -std=c17 -Wall -Wextra \
    -I"C:/Program Files/glad" \
    -I"C:/Program Files/glfw-3.4.bin.WIN64/include"

LIBS = -L"C:/Program Files/glfw-3.4.bin.WIN64/lib-mingw-w64" \
    -lglfw3 -lopengl32 -lgdi32

D3DLIBS = -ld3d11 -ldxgi -ld3dcompiler -ldxguid -luser32

GLAD = C:/Program\ Files/glad/glad.c

.PHONY: main graph d3d grass tree voxel_tree

main graph:
	$(CC) $@.c "$(subst \ , ,$(GLAD))" $(CFLAGS) $(LIBS) -o $@.exe

d3d:
	$(CC) main_d3d11.c engine_d3d11.c -std=c17 -Wall -Wextra -O2 $(D3DLIBS) -o app.exe
grass:
	$(CC) grass.c engine_d3d11.c -std=c17 -Wall -Wextra -O2 $(D3DLIBS) -o grass.exe
tree:
	$(CC) tree.c engine_d3d11.c -std=c17 -Wall -Wextra -O2 $(D3DLIBS) -o tree.exe
voxel_tree:
	$(CC) voxel_tree.c engine_d3d11.c -std=c17 -Wall -Wextra -O2 $(D3DLIBS) -o voxel_tree.exe
