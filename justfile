set windows-shell := ["powershell.exe", "-NoLogo", "-Command"]

exe := if os() == "windows" { "build/localemu.exe" } else { "build/localemu" }


# configure the project
setup:
	cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug

# build
build: setup
	cmake --build build

# build and run
run: build
	./{{exe}}

# remove build output
clean:
	cmake -E rm -rf build
