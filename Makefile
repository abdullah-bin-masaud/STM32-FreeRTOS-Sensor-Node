# make test   host unit tests + Python decoder tests
# make fw     firmware for the real board (firmware/build/sensor_node.elf/.bin)
# make sim    firmware for Renode + automated scenario
# make flash  flash a connected STM32F4-Discovery with st-flash
.PHONY: test fw sim flash
test:
	$(MAKE) -C tests test
	python3 -m pytest -q tests/test_telemetry_py.py
fw:
	$(MAKE) -C firmware
sim:
	$(MAKE) -C firmware SIM=1
	python3 tools/sim_test.py
flash: fw
	st-flash --reset write firmware/build/sensor_node.bin 0x08000000
