# Build with plan9port's mk:  mk, mk test, mk data, mk clean.
# For Plan 9 proper use mkfile.plan9 (see README.md).
CC=9c
LD=9l
AR=9ar
CFLAGS=-Iinclude -Isrc
LIB=o/libkit.a
HFILES=include/kit.h src/impl.h

# one name per file in src/; plat_p9p is the plan9port platform file
SRC=util theme theme_data icons_data paint kit layout event run plat_p9p classes\
	w_box w_basic w_button w_field w_toggle w_slider w_list w_tabs
OFILES=${SRC:%=o/%.o}

all:V: $LIB o/kitview

o/%.o: src/%.c $HFILES
	mkdir -p o
	$CC $CFLAGS -o $target src/$stem.c

$LIB: $OFILES
	rm -f $LIB
	$AR rc $LIB $OFILES

o/kitview: tools/kitview.c $LIB
	$CC $CFLAGS -o o/kitview.o tools/kitview.c
	$LD -o $target o/kitview.o $LIB

o/t_layout: tests/t_layout.c $LIB
	$CC $CFLAGS -o o/t_layout.o tests/t_layout.c
	$LD -o $target o/t_layout.o $LIB

# regenerate src/icons_data.c and src/theme_data.c after editing icons/ or themes/
data:V:
	tools/mkdata

test:V: all o/t_layout
	tests/run

clean:V:
	rm -rf o
