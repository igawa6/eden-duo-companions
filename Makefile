EDEN_SOURCE_ROOT ?= $(abspath ../sdk/eden-duo-1.4.0)
BUILD = build-ffr

.PHONY: configure test tnr
configure:
	cmake -S native/modules -B $(BUILD) -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DEDEN_FFR_STANDALONE=ON -DEDEN_SOURCE_ROOT="$(EDEN_SOURCE_ROOT)"

test: configure
	cmake --build $(BUILD) -j6 --target dsmod-ffr-test
	python3 tests/tdd/run.py

tnr: configure
	cmake --build $(BUILD) -j6 --target ffr-replay
	python3 tests/tnr/check.py
