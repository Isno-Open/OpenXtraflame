// La mise a jour depuis GitHub : quelle image proposer a CETTE carte. Sans import : firmware/test/ota_target.sh
// charge ce fichier sous Node nu pour essayer otaAssetUrl, comme le firmware et la publication.

/* Depot des versions publiees : une seule definition. */
export const OTA_REPO = 'Isno-Open/OpenXtraflame';
export const OTA_RELEASES_URL = `https://api.github.com/repos/${OTA_REPO}/releases/latest`;

export interface NamedAsset { name: string; browser_download_url: string }

/* L'adresse de l'image de la carte dans une version publiee, ou null : le nom EXACT que donne le firmware
   (ota_asset de /config.json, engendre depuis boards/<carte>.json), jamais un repli vers l'image d'une autre
   carte. Une carte inconnue (want vide) ou une version sans cette image ne se voit rien proposer. */
export function otaAssetUrl(assets: readonly NamedAsset[] | undefined, want: string | null): string | null {
  if (!want) return null;
  const asset = (assets ?? []).find(x => x.name === want);
  return asset ? asset.browser_download_url : null;
}

/* La carte est-elle revenue du launcher ? La page a vu la coupure, ou la version a change. La coupure seule ne
   suffit pas : un telephone verrouille pendant l'installation ne la voit jamais. */
export const backFromLauncher = (sawDown: boolean, before: string, now: string): boolean =>
  sawDown || (before !== '' && now !== before);
