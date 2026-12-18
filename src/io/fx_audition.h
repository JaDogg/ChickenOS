/* Send-rack FX process wrap: mix pad audition into the active send path. */
#ifndef FX_AUDITION_H
#define FX_AUDITION_H

void fx_audition_install(void);
void fx_audition_restore(void);
void fx_audition_wrapped_process(void *self, void *in, void *out, void *key);

#endif