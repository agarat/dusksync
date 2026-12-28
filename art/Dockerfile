# Tools for music.py. From the root: docker build -t dusksync-music art && docker run --rm -v "$PWD":/w dusksync-music
FROM debian:trixie
RUN apt-get update && apt-get install -y --no-install-recommends python3 fluidsynth fluid-soundfont-gm ffmpeg
ENV HOME=/tmp
WORKDIR /w
CMD ["python3", "art/music.py"]
