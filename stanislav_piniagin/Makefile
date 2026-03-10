all: release

clean:
	rm -rf build

prepare-project-release:
	cmake -S. -Bbuild/release -DCMAKE_BUILD_TYPE=Release -DDEBUG_PRINT=ON

prepare-project-debug:
	cmake -S. -Bbuild/debug -DCMAKE_BUILD_TYPE=Debug -DDEBUG_PRINT=ON

release:
	make -C build/release

debug:
	make -C build/debug

