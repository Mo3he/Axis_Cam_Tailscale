To build, from main directory

docker build -f aarch64/Dockerfile --tag aarch64 .

docker cp $(docker create aarch64):/opt/app ./build
