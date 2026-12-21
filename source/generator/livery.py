# Убирает спонсорские логотипы из ливрей: квантование в палитру + модальный фильтр (тонкий текст исчезает)
import sys, numpy as np
from PIL import Image
from scipy import ndimage
def clean(src, dst, pal, out_cols, size=31, res=2048):
    im = np.asarray(Image.open(src).convert('RGB').resize((res, res), Image.LANCZOS)).astype(np.float32) / 255
    P = np.array(pal, np.float32)
    lab = np.argmin(((im[:, :, None, :] - P[None, None]) ** 2).sum(-1), axis=2)
    # модальный фильтр: для каждого класса — доля в окне, берём максимум
    sc = np.stack([ndimage.uniform_filter((lab == k).astype(np.float32), size) for k in range(len(P))], -1)
    lab2 = np.argmax(sc, -1)
    O = np.array(out_cols, np.float32)[lab2]
    O = ndimage.gaussian_filter(O, (1.2, 1.2, 0))
    Image.fromarray((O * 255).clip(0, 255).astype(np.uint8)).save(dst, quality=92)
if __name__ == '__main__':
    M = 'mi/'
    # McLaren: белый/красный/чёрный → белый (краска), тёмный акцент, чёрный карбон
    clean(M + 'mcl/body_mat.webp', 'liv/mcl_body.png', [(1, 1, 1), (0.85, 0.15, 0.1), (0.02, 0.02, 0.02)], [(1, 1, 1), (0.3, 0.3, 0.32), (0.035, 0.035, 0.04)])
    # Supra: белый/красный/чёрный/серый
    clean(M + 'supra/05_-_Default.webp', 'liv/supra_body.png', [(1, 1, 1), (0.8, 0.05, 0.08), (0.03, 0.03, 0.03), (0.5, 0.5, 0.5)], [(1, 1, 1), (0.28, 0.28, 0.3), (0.035, 0.035, 0.04), (1, 1, 1)])
    for n in ('08', '09'):
        clean(M + 'supra/%s_-_Default.webp' % n, 'liv/supra_%s.png' % n, [(0.45, 0.45, 0.45), (0.8, 0.05, 0.08), (0.03, 0.03, 0.03), (1, 1, 1), (0.2, 0.2, 0.2)],
              [(0.42, 0.42, 0.43), (0.42, 0.42, 0.43), (0.05, 0.05, 0.05), (0.42, 0.42, 0.43), (0.2, 0.2, 0.2)], size=41, res=1024)
    # McLaren glass_details: стереть эмблему (центр)
    g = np.asarray(Image.open(M + 'mcl/glass_details_mat.webp').convert('RGB')).copy()
    h, w = g.shape[:2]; g[int(h*.25):int(h*.58), int(w*.42):int(w*.82)] = g[int(h*.6), int(w*.62)]
    Image.fromarray(g).save('liv/mcl_glass.png')
