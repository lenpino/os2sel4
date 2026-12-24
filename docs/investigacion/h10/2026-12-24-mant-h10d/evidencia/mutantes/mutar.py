import sys
p='lib/files/files.c'; s=open(sys.argv[2]).read(); m=sys.argv[1]
def rep(old,new):
    global s; assert s.count(old)==1,(m,old[:60]); s=s.replace(old,new)
if m=='bytes':
    rep('    *bytes = k * u;\n    return 1;','    *bytes = despues - antes;\n    return 1;')
elif m=='sin_redondeo_antes':
    rep('- (antes / u + (antes % u != 0));','- (antes / u);')
elif m=='sin_redondeo_despues':
    rep('k = despues / u + (despues % u != 0) -','k = despues / u -')
elif m=='suma_desborda':
    rep('    if (n > UINT64_MAX - pos)\n        return 0;\n','')
elif m=='producto_desborda':
    rep('    if (k > UINT64_MAX / u)\n        return 0;\n','')
elif m=='libera_libre':
    rep('''    if (crece - de_reserva != 0 && (st = files_libre(fs, o->vol, &libre)) != OS_OK) {
        liberar(fs, r);''','''    if (crece - de_reserva != 0 && (st = files_libre(fs, o->vol, &libre)) != OS_OK) {''')
elif m=='libera_sin_memoria':
    rep('''        liberar(fs, r);
        return desde == 0 ? OS_OK : OS_NO_MEMORY;
    }
    if (st == OS_OK)''','''        return desde == 0 ? OS_OK : OS_NO_MEMORY;
    }
    if (st == OS_OK)''')
elif m=='libera_falla_pfs':
    rep('''         * it was; what the volume holds is the state of the failed step. */
        liberar(fs, r);''','''         * it was; what the volume holds is the state of the failed step. */''')
elif m=='libera_ultimo':
    rep('''    if (desde + n >= total)
        liberar(fs, r);   /* the last chunk */''','')
elif m=='libera_abandonada':
    rep('''    if (desde == 0)
        liberar(fs, r);   /* a new call''','''    if (0)
        liberar(fs, r);   /* a new call''')
elif m=='libera_drenar':
    rep('''void files_drenar(struct files_fs *fs, uint32_t pid, uint32_t ranura)
{
    liberar(fs, reserva_de(fs, pid, ranura));''','''void files_drenar(struct files_fs *fs, uint32_t pid, uint32_t ranura)
{
    (void)fs; (void)pid; (void)ranura;''')
elif m=='libera_proceso':
    rep('''        liberar(fs, reserva_de(fs, pid, i));''','''        { (void)i; (void)pid; }''')
else: raise SystemExit('?')
open(p,'w').write(s)
