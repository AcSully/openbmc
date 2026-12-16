# phosphor-inventory-manager consumes inventory event YAML from its build
# sysroot (YAML_PATH). Stage the ATK rules before building the manager.
DEPENDS:append = " atk-inventory-data"

# Load platform sensor associations from atk-inventory-data at runtime.
PACKAGECONFIG:append = " associations"
