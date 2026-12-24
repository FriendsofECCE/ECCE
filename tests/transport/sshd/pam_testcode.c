/* A made-up one-time code for the disposable test sshd: any number larger
 * than the last one accepted, so that no code works twice. */
#include <security/pam_modules.h>
#include <security/pam_ext.h>
#include <stdio.h>
#include <stdlib.h>

int pam_sm_authenticate(pam_handle_t *h, int flags, int argc, const char **argv)
{
  char *code = NULL;
  long last = 0, now;
  FILE *f = fopen("/run/lastcode", "r");
  (void)flags; (void)argc; (void)argv;
  if (f) { if (fscanf(f, "%ld", &last) != 1) last = 0; fclose(f); }
  if (pam_prompt(h, PAM_PROMPT_ECHO_OFF, &code, "Verification code: ") != PAM_SUCCESS || !code)
    return PAM_AUTH_ERR;
  now = atol(code);
  free(code);
  if (now <= last) return PAM_AUTH_ERR;
  f = fopen("/run/lastcode", "w");
  if (f) { fprintf(f, "%ld\n", now); fclose(f); }
  return PAM_SUCCESS;
}
int pam_sm_setcred(pam_handle_t *h, int f, int c, const char **v)
{ (void)h; (void)f; (void)c; (void)v; return PAM_SUCCESS; }
