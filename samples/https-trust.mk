# SPDX-License-Identifier: CC0-1.0

ca_bundle := $(shell $(NXDK_PKG_CONFIG) --variable=bundle ca-certificates)
ca_license := $(shell $(NXDK_PKG_CONFIG) --variable=license ca-certificates)
ifeq ($(and $(ca_bundle),$(ca_license)),)
$(error Install the ca-certificates Xbox package)
endif

$(OUTPUT_DIR)/default.xbe: $(OUTPUT_DIR)/cacert.pem $(OUTPUT_DIR)/ca-certificates-MPL-2.0.txt

$(OUTPUT_DIR)/cacert.pem: $(ca_bundle) | $(OUTPUT_DIR)
	cp "$<" "$@"

$(OUTPUT_DIR)/ca-certificates-MPL-2.0.txt: $(ca_license) | $(OUTPUT_DIR)
	cp "$<" "$@"
