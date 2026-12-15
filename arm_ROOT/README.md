To build from main directory

docker build -f arm_ROOT/Dockerfile --tag arm_root .

docker cp $(docker create arm_root):/opt/app ./build
