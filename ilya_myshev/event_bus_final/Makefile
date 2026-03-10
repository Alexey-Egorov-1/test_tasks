all: prepare-project-release release
 
prepare-project-release:
	cmake -S. -Bbuild/release -DCMAKE_BUILD_TYPE=Release -DDEBUG_PRINT=ON
 
release:
	make -C build/release
 
debug:
	make -C build/debug
