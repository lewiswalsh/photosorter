#!/bin/bash

# Install libexif:
#  sudo apt-get install -y libexif-dev

gcc sort_photos.c -o sort_photos -lexif
