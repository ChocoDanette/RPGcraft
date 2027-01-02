# RPGcraft - appli de mise a jour par Wi-Fi (rpgcraft-maj.nds)
#
# Utilise le Makefile standard de BlocksDS, avec DSWifi (Wi-Fi), libcurl et
# Mbed TLS (HTTPS). Tout est deja dans l'image Docker de BlocksDS ; sur PC :
#   wf-pacman -Sy toolchain-gcc-arm-none-eabi-zlib blocksds-mbedtls blocksds-libcurl

export BLOCKSDS		?= /opt/wonderful/thirdparty/blocksds/core
export BLOCKSDSEXT	?= /opt/wonderful/thirdparty/blocksds/external

NAME		:= rpgcraft-maj
GAME_TITLE	:= Mise a jour RPGcraft/PVwatch
GAME_SUBTITLE	:= Telecharge le dernier build
GAME_AUTHOR	:= ChocoDanette

SOURCEDIRS	:= source
BINDIRS		:= certs

# Coeur ARM7 avec le Wi-Fi. La version "debug" affiche un journal a l'ecran.
ARM7ELF		:= $(BLOCKSDS)/sys/arm7/main_core/arm7_dswifi_debug.elf

LIBS		:= -ldswifi9 -lnds9 -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lz
LIBDIRS		:= $(BLOCKSDS)/libs/dswifi \
		   $(BLOCKSDSEXT)/libcurl \
		   $(BLOCKSDSEXT)/mbedtls

include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile
