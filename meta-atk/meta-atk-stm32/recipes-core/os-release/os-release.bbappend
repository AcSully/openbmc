# meta-phosphor supplies run_git() and disables parse caching for os-release.
# Resolve the values at parse time so each revision changes the task signature.
python __anonymous() {
    if d.getVar("MACHINE") != "atk-stm32mp257d":
        return

    import re
    sha = run_git(d, "rev-parse --verify HEAD")
    if not sha or not re.fullmatch(r"[0-9a-f]{40,64}", sha):
        bb.fatal("Cannot identify the ATK firmware source revision")
    version = run_git(d, "describe --tags --always --abbrev=12 --dirty") or sha[:12]
    version = re.sub(r"[^A-Za-z0-9._-]", "-", version)
    d.setVar("VERSION", version)
    d.setVar("VERSION_ID", version.lower())
    d.setVar("EXTENDED_VERSION", sha)
}
