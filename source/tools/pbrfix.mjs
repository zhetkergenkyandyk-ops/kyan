// Правка PBR-материалов машин по именам: хром — зеркальный, диски — светлый алюминий, шины — матовая резина,
// крашеные детали — под лаком (KHR_materials_clearcoat), «полуметалл» без карты металличности — обычный диэлектрик.
// node pbrfix.mjs <car> <file.glb>...   (правит файлы на месте, повторный запуск ничего не портит)
import { NodeIO } from '@gltf-transform/core';
import { ALL_EXTENSIONS, KHRMaterialsClearcoat } from '@gltf-transform/extensions';
import draco3d from 'draco3dgltf';
const io = new NodeIO().registerExtensions(ALL_EXTENSIONS).registerDependencies({ 'draco3d.decoder': await draco3d.createDecoderModule(), 'draco3d.encoder': await draco3d.createEncoderModule() });
const car = process.argv[2];
// правила: [регэксп имени, {base: [r,g,b] | null, met, rough, cc, rename}]
const common = [
  [/chrome|^mirror$|rim2/i, { base: [0.95, 0.95, 0.96], met: 1, rough: 0.05 }],
  [/^(rims?|rims\.001|rims_chromes)$/i, { met: 1, rough: 0.16 }],
  [/rubber|tire|tyre|tread/i, { met: 0, rough: 0.9 }],
  [/glass|cover/i, { rough: 0.02 }],
];
const per = {
  komar: [[/^chrome$/i, { base: [0.92, 0.92, 0.93], met: 1, rough: 0.07 }]],
  aero: [[/^Material\.002$/, { met: 0, rough: 0.34, cc: 1 }], [/^rims\.001$/, { base: [0.82, 0.83, 0.85], met: 1, rough: 0.18 }],
         [/^metal_1/, { base: [0.72, 0.72, 0.74], met: 1, rough: 0.28 }], [/brakeCalipers/, { met: 0, rough: 0.32, cc: 1 }], [/plasticBlur/, { rough: 0.38 }]],
  concept: [[/^Hardware$/, { base: [0.62, 0.62, 0.64], met: 1, rough: 0.3 }], [/^Paint 2/, { met: 0, rough: 0.32, cc: 1 }],
            [/^Tireside$/, { met: 0, rough: 0.88 }], [/^Tiretread$/, { met: 0, rough: 0.92 }], [/^Rim1$/, { met: 0, rough: 0.34, cc: 1 }],
            [/^Brake$/, { met: 0, rough: 0.32, cc: 1 }], [/^Disc$/, { rough: 0.45 }]],
  kaze: [[/^0[345]_-_Default$/, { met: 0, rough: 0.36, cc: 1 }], [/^10_-_Default$/, { met: 0 }], [/^11_-_Default$/, { base: [0.6, 0.6, 0.62], met: 1, rough: 0.3 }]],
  gt: [[/^Carbon_Fiber$/, { met: 0, rough: 0.32, cc: 1 }], [/^metal_gray$/, { base: [0.82, 0.83, 0.85], met: 1, rough: 0.2 }],
       [/^Ferrari_Yellow$/, { met: 0, rough: 0.33, cc: 1, rename: 'caliper_paint' }], [/^Turn_Signal_LED$/, { met: 0 }], [/^metal_chrome$/, { rough: 0.04 }]],
  formula: [],
  fulmine: [[/^mat_ext_carbon$/, { met: 0, rough: 0.3, cc: 1 }], [/^ext_claw$/, { cc: 1 }]],
  vento: [[/^(CHASIS_KEVLAR|INT_Carbon_Kevlar|INT_CARBON_BLACK)$/, { met: 0, rough: 0.35 }], [/^EXT_CALIPER$/, { met: 0, rough: 0.33, cc: 1 }],
          [/^EXT_RIM$/, { met: 0.9, rough: 0.3 }]],
  trophy: [[/^black\.038$/, { met: 0, rough: 0.45 }], [/^(dash_plastic01|tdu2_leather2|cloth09|carpet02_c_mip0|alcantara_diff_DASHBOARD|org_grain_004_w_INTERIOR_TRIM|t_cabin_d|t_grid_a_d|t_grid_f_d)$/, { met: 0 }],
           [/SECONDARY\.010/, { met: 0, rough: 0.33, cc: 1 }], [/^wheel_01_diff/, { met: 0, rough: 0.9 }]],
  classic: [[/^Mesh2Mtl$/, { base: [0.9, 0.9, 0.92], met: 1, rough: 0.1 }], [/^Mesh1Mtl$/, { met: 0, rough: 0.9 }]],
};
const rules = [...(per[car] || []), ...common];
for (const f of process.argv.slice(3)) {
  const doc = await io.read(f);
  const ccExt = doc.createExtension(KHRMaterialsClearcoat);
  for (const m of doc.getRoot().listMaterials()) {
    const n = m.getName() || ''; let hit = rules.find(([re]) => re.test(n)); const r = hit ? hit[1] : {};
    const hasMR = !!m.getMetallicRoughnessTexture();
    if (r.base) { const f0 = m.getBaseColorFactor(); m.setBaseColorFactor([...r.base, f0[3]]); }
    if (r.met !== undefined) m.setMetallicFactor(r.met);
    else if (!hasMR && m.getMetallicFactor() > 0.05 && m.getMetallicFactor() < 0.95 && m.getAlphaMode() === 'OPAQUE') m.setMetallicFactor(0);   // «полуметалл» → диэлектрик
    if (r.rough !== undefined) m.setRoughnessFactor(r.rough);
    if (r.cc) m.setExtension('KHR_materials_clearcoat', ccExt.createClearcoat().setClearcoatFactor(r.cc).setClearcoatRoughnessFactor(0.04));
    if (r.rename) m.setName(r.rename);
    console.log(f.split('/').slice(-2).join('/'), n.padEnd(26), hit ? 'rule' : '    ', 'met', m.getMetallicFactor().toFixed(2), 'r', m.getRoughnessFactor().toFixed(2), r.cc ? 'CC' : '');
  }
  await io.write(f, doc);
}
