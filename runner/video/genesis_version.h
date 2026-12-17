/* genesis_version.h
 * Layout do registrador de versao do Mega Drive (leitura em $A10001).
 *
 *  bit 7  MODE : 1 = overseas (fora do Japao), 0 = Japan
 *  bit 6  VMOD : 1 = PAL (50 Hz), 0 = NTSC (60 Hz)
 *  bit 5  DISK : 0 = unidade de expansao (Mega-CD) conectada, 1 = nao conectada
 *  bit 4       : reservado, sempre 0
 *  bits 3..0   : versao do hardware (0 no BlastEm)
 */
#ifndef GENESIS_VERSION_H
#define GENESIS_VERSION_H

#define GBUS_MODE_OVERSEAS      0x80u   /* bit 7 */
#define GBUS_MODE_JAPAN         0x00u
#define GBUS_VMOD_PAL           0x40u   /* bit 6 */
#define GBUS_VMOD_NTSC          0x00u
#define GBUS_DISK_ABSENT        0x20u   /* bit 5 = 1 -> nada conectado */
#define GBUS_DISK_PRESENT       0x00u   /* bit 5 = 0 -> Mega-CD ligado */
#define GBUS_HWVER_MASK         0x0Fu   /* bits 3..0 */

/* overseas + NTSC + sem disco + hwver 0  =  0x80 | 0x00 | 0x20 | 0x00 */
#define GBUS_VERSION_OVERSEAS_NTSC_NOCD  0xA0u

_Static_assert((GBUS_VERSION_OVERSEAS_NTSC_NOCD & GBUS_VMOD_PAL) == 0u,
               "default nao pode ter bit6 (VMOD) ligado: isso seria PAL");
_Static_assert((GBUS_VERSION_OVERSEAS_NTSC_NOCD & GBUS_DISK_ABSENT) != 0u,
               "default sem CD precisa do bit5 ligado");
_Static_assert((GBUS_VERSION_OVERSEAS_NTSC_NOCD & GBUS_HWVER_MASK) == 0u,
               "hwver default e 0 no BlastEm");

/* has_cd != 0  ->  limpa o bit 5 (Mega-CD presente). NAO toca no bit 6. */
static inline unsigned gbus_default_version(int has_cd)
{
    unsigned v = GBUS_VERSION_OVERSEAS_NTSC_NOCD;
    if (has_cd != 0)
        v &= (unsigned)~GBUS_DISK_ABSENT;   /* v &= ~0x20u */
    return v;
}

#endif /* GENESIS_VERSION_H */
