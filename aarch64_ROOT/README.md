To build, from main directory

docker build -f aarch64_ROOT/Dockerfile --tag aarch64_root .

docker cp $(docker create aarch64_root):/opt/app ./build
