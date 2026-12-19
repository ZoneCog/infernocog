# needs plan9port: PLAN9 set and $PLAN9/bin in PATH
all: studio

studio: studio.o ui.o
	9l -o studio studio.o ui.o

%.o: %.c ui.h
	9c $<

clean:
	rm -f *.o studio
