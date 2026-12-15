To build from main directory

docker build -f arm/Dockerfile --tag arm .

docker cp $(docker create arm):/opt/app ./build
