TRACE_EVENTS:append:atk-stm32mp257d = " sched:sched_switch"

# The base recipe adds an empty line after TRACE_EVENTS. The script writes each
# line to set_event, where an empty line clears the selected events.
do_install:append:atk-stm32mp257d() {
	sed -i '/^[[:space:]]*$/d' ${D}${sysconfdir}/trace-events.conf
}
