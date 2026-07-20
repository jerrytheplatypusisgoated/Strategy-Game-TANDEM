#!/usr/bin/env bash
set -e
BUILD_DIR=build
APP_NAME=MyGame.app
BUNDLE_DIR=${BUILD_DIR}/${APP_NAME}/Contents/MacOS
mkdir -p "${BUNDLE_DIR}"
cp "${BUILD_DIR}/military_app" "${BUNDLE_DIR}/"
cp Contents/Info.plist "${BUILD_DIR}/${APP_NAME}/Contents/"
echo "Bundle created at ${BUILD_DIR}/${APP_NAME}"
