# Windows only (tonivo/build.sh): newlib's libc.a and libm.a list thousands of objects, more than a Windows command
# line holds. Included after newlib's own Makefile, these rules replace its two archive rules with response files.
include Makefile

libc.a: $(libc_a_OBJECTS) $(libc_a_DEPENDENCIES)
	$(file >libc.rsp,$(sort $(libc_a_OBJECTS)) $(MATHOBJS_IN_LIBC:%=libc/%))
	rm -f $@
	$(AR) rcs $@ @libc.rsp
	$(RANLIB) $@

libm.a: $(libm_a_OBJECTS) $(libm_a_DEPENDENCIES)
	$(file >libm.rsp,$(sort $(libm_a_OBJECTS)))
	rm -f $@
	$(AR) rcs $@ @libm.rsp
	$(RANLIB) $@
