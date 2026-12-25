import sys
p='servers/time/late.c'; s=open(sys.argv[2]).read(); m=sys.argv[1]
def rep(a,b):
    global s; assert s.count(a)==1,(m,a); s=s.replace(a,b)
if m=='linea_inclusiva':      # a delay of exactly 155 ms writes the line
    rep('if (delay <= l->line_threshold_ns) {','if (delay < l->line_threshold_ns) {')
elif m=='clase_con_linea':    # the class decided by the line threshold
    rep('if (l->last.overdue_ns > l->threshold_ns)','if (l->last.overdue_ns > l->line_threshold_ns)')
    rep('ev->since_load_ns - l->last.count_ns > l->threshold_ns','ev->since_load_ns - l->last.count_ns > l->line_threshold_ns')
elif m=='maximo_ultimo':      # the maximum keeps the last minor delay
    rep('if (delay > l->minor_max_ns)\n            l->minor_max_ns = delay;','l->minor_max_ns = delay;')
elif m=='menores_al_limite':  # the minor waits count for the limit of lines
    rep('        l->minor++;\n','        l->minor++;\n        l->lines++;\n')
elif m=='edad_retraso':       # the age is the delay, not the clock
    rep('ev->age_ns = now;','ev->age_ns = delay;')
elif m=='umbral_clase_62':    # a delay of exactly 62 ms counted as minor
    rep('if (now <= deadline || now - deadline <= l->threshold_ns)','if (now <= deadline || now - deadline < l->threshold_ns)')
elif m=='menores_no_copiados':# the event line does not carry the counters
    rep('    ev->minor = l->minor;\n','    ev->minor = 0;\n')
else: raise SystemExit('?')
open(p,'w').write(s)
