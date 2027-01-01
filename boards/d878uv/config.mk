# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The RadioFoundry Authors
# AT-D878UVII Plus feature defaults (config/features.mk lists them all). Bring-up state: docs/testing/d878uv-bringup.md.
# RAM is the limit (96 KB, no CCM)
# What the hardware can't do
CONFIG_AM_RX ?= n
BOARD_UNSUPPORTED += AM_RX	# no air band receiver: the AT1846S is FM only (docs/spec/airband-and-broadcast.md)
BOARD_UNSUPPORTED += FONT_XL	# the 160x128 panel is too small for the large font (it is for 240 px and wider)
# What the hardware can do but this radio's driver or glue doesn't yet (the bring-up plan's later tasks)
# DMR through the SCT3258 baseband, which carries its own vocoder and plays the voice to the codec itself
# (CAP_MODEM_VOICE). What needs the voice frames on the MCU is not written; with DMR on, what
# needs RAM this radio doesn't have is off (as on the family's other GD32 board)
CONFIG_DMR ?= y
BOARD_NO_PCM := y
CONFIG_HOTSPOT ?= n
CONFIG_SFR ?= n
ifeq ($(CONFIG_DMR),n)
# Without DMR the default image, which doesn't transmit, has no way out for APRS
CONFIG_APRS ?= n
endif
ifeq ($(CONFIG_APRS_DMR),n)
CONFIG_APRS ?= n	# the same, with APRS over DMR off
endif
ifeq ($(CONFIG_DMR),y)
CONFIG_USB_NETWORK ?= n
CONFIG_ZONE_SHARE ?= n
CONFIG_DMR_TRUNK ?= n
endif
BOARD_NOT_WRITTEN += HOTSPOT	# needs the voice frames on the MCU: the baseband's frame bypass isn't written
BOARD_NOT_WRITTEN += HOTSPOT_SPLIT	# needs the hotspot (above)
BOARD_NOT_WRITTEN += SFR	# needs the voice frames on the MCU (above)
BOARD_NOT_WRITTEN += NET_USRP	# needs an audio tap (PCM both ways)
BOARD_NOT_WRITTEN += BCAST_FM	# the RDA5807-family receiver answers on I2C; its driver isn't wired up yet
# The core's storage in RadioFoundry's own NAND range (nand_store_cfg.h). Off until this radio's blocks are surveyed:
# without it nothing is ever written to the NAND, and settings and channels last until power off
CONFIG_NAND_STORAGE ?= n
BOARD_NOT_WRITTEN += BT_PTT	# the Bluetooth/APRS daughter board's link isn't measured on this radio
BOARD_NOT_WRITTEN += BT	# the Bluetooth/APRS daughter board's link isn't measured on this radio
BOARD_NOT_WRITTEN += BT01	# needs BT (above)
BOARD_NOT_WRITTEN += BT_AUDIO	# needs BT (above)
BOARD_NOT_WRITTEN += BT_HOSTLINK	# needs BT (above)
# P25 and NXDN run on the soft modem from the RF chip's demodulator: that tap isn't
# measured on this radio yet. Off by name (as their RAM must be, with DMR on)
BOARD_NOT_WRITTEN += YSF	# the same demodulator tap as P25 (below)
BOARD_NOT_WRITTEN += P25	# the demodulator tap the soft modem samples isn't measured on this radio
BOARD_NOT_WRITTEN += P25_TRUNK	# needs P25 (above)
BOARD_NOT_WRITTEN += NXDN	# the same tap (above)
BOARD_NOT_WRITTEN += NXDN_SCRAMBLER	# needs NXDN (above)
# APRS receive samples the RF chip's audio on PC0, and transmit is the RF chip's tone generator (afsk_d878uv.c), only in
# an image that may transmit (D878UV_TX): else the board gives no tx_start and the core sends nothing on FM
CONFIG_APRS_IGATE ?= n	# RAM
# RAM with DMR on, as on the family's other GD32 board: satellite tracking and signaling tones don't fit
CONFIG_BANDSCOPE ?= y
CONFIG_TOOL_HELP ?= y
CONFIG_APRS_RADAR ?= $(if $(filter n,$(CONFIG_APRS) $(CONFIG_APRS_AFSK) $(CONFIG_APRS_RX)),n,y)
CONFIG_SCAN_LISTS ?= $(if $(filter n,$(CONFIG_SCAN) $(CONFIG_ZONE_EDIT) $(CONFIG_CHANNEL_EDIT) $(CONFIG_CHANNEL_LIST)),n,y)	# lists are edited with the zone editor
CONFIG_DMR_ARC4 ?= $(if $(filter n,$(CONFIG_DMR) $(CONFIG_DMR_PRIVACY) $(CONFIG_DMR_AES)),n,y)
# Keys go in over USB and never come out. The three it can't cover are left out with it
CONFIG_KEYS_WRITE_ONLY ?= y
ifeq ($(CONFIG_KEYS_WRITE_ONLY),y)
CONFIG_CPS_FAST ?= n
CONFIG_DEBUG_MEM ?= n
endif
CONFIG_NEARBY ?= $(if $(filter n,$(CONFIG_DMR) $(CONFIG_APRS) $(CONFIG_SCAN)),n,y)	# its distances are APRS's
CONFIG_SATELLITE_TLE ?= n
CONFIG_SIG_TONES ?= n
# Left out of tools/ci.sh's maximal configuration: what doesn't fit the RAM with DMR on (above), as on the family's
# other GD32 board. The USB network adapter and everything that runs on it, zone sharing, Tier III trunking, satellite
# tracking, signaling tones and voice capture (off by default, a bench tool)
# NAND_STORAGE is left out for safety, not RAM (above); CPS_FAST and DEBUG_MEM as write-only keys rule them out
MAXIMAL_SKIP := NAND_STORAGE CPS_FAST DEBUG_MEM USB_NETWORK NET_PPP DMR_IP_GATEWAY NET_TCP NET_KISS NET_HTTP NET_HTTP_GZIP NET_WEBCTL NET_RIGCTL \
	NET_APRSIS MDNS TFTP TFTP_IDDB SNMP DMR_CONTROL_STATION ZONE_SHARE DMR_TRUNK DMR_TRUNK_TX DMR_TRUNK_SUPL \
	DMR_TRUNK_GW SATELLITE_TLE SIG_TONES VOICE_CAPTURE
MAXIMAL_VARS := CONFIG_SATELLITE_TLE=n CONFIG_SIG_TONES=n
