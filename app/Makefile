# Command-line build through the BB10 NDK's Cascades make rules.
#   make Device-Release   -> arm/o.le-v7/VaachakLeisure.so
#   make Device-Debug     -> arm/o.le-v7-g/VaachakLeisure
QMAKE_TARGET  = VaachakLeisure
PROJECT_DIR   := $(dir $(word $(words $(MAKEFILE_LIST)),$(MAKEFILE_LIST)))
I18N_DIR      := $(PROJECT_DIR)/translations

include mk/cs-base.mk
