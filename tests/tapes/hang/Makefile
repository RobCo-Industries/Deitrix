# A test holotape for the DATA tab that spins with no call: the hang rule
# of Pip-OS ends it and holo_launch returns -PIP_ETIMEDOUT.
# tests/test_data.py builds it.
PIPOS_SDK ?= ../../../external/pip-os/sdk
IMAGE     := HANG.HTP
KIND      := holotape
NAME      := HANG
TITLE     := Hang test tape
VERSION   := 1.0.0
SUBTYPE   := utility
SRCS      := main.c
include $(PIPOS_SDK)/pipos-app.mk
