.PHONY: all configure test run clean
all: configure
	cmake --build --preset linux-hell-editor
configure:
	cmake --preset linux-hell-editor
test: all
	ctest --preset linux-hell-editor
run: all
	./Run_HellEditor.sh
clean:
	cmake --build --preset linux-hell-editor --target clean
