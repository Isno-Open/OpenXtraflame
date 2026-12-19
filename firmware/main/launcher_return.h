/**
 * openextraflame - retour au launcher ISNO par un appui long sur le bouton.
 *
 * Sur une carte lancee par le launcher (la Super), un appui de 3 s sur le bouton que
 * la carte declare (`ui.button`) efface la note de demarrage du launcher et redemarre :
 * le chargeur, qui lit une note effacee comme NONE, demarre alors le launcher.
 * Sans bouton declare, ou sans partition de note (pas de launcher), rien ne se passe.
 */
#pragma once

/* Lance la surveillance du bouton, si la carte en a un et si un launcher est la. */
void launcher_return_start(void);
