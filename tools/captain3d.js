/* Three.js 3D Human Astronaut Captain Digital Twin */
(function (global) {
  function createCaptain3D(containerId, isSleepMode) {
    const container = document.getElementById(containerId);
    if (!container || typeof THREE === 'undefined') return null;

    const w = container.clientWidth || 350;
    const h = container.clientHeight || 340;

    const scene = new THREE.Scene();
    scene.background = new THREE.Color(0x060b14);
    scene.fog = new THREE.FogExp2(0x060b14, 0.08);

    const camera = new THREE.PerspectiveCamera(32, w / h, 0.1, 50);
    if (isSleepMode) {
      camera.position.set(0.35, 0.75, 4.1);
      camera.lookAt(0, 0.25, 0);
    } else {
      camera.position.set(0, 0.45, 3.9);
      camera.lookAt(0, 0.35, 0);
    }

    const renderer = new THREE.WebGLRenderer({ antialias: true, powerPreference: 'high-performance' });
    renderer.setSize(w, h);
    renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2));
    renderer.shadowMap.enabled = true;
    renderer.toneMapping = THREE.ACESFilmicToneMapping;
    renderer.toneMappingExposure = 1.15;
    container.innerHTML = '';
    container.appendChild(renderer.domElement);

    // 3-Point Studio + Cockpit Rim Lighting
    const hemi = new THREE.HemisphereLight(0x93c5fd, 0x0f172a, 0.75);
    scene.add(hemi);

    const keyLight = new THREE.DirectionalLight(0xfff1e6, 1.55);
    keyLight.position.set(2.2, 2.8, 3.2);
    keyLight.castShadow = true;
    scene.add(keyLight);

    const fillLight = new THREE.DirectionalLight(0x60a5fa, 0.55);
    fillLight.position.set(-2.5, 1.0, 2.0);
    scene.add(fillLight);

    const rimLight = new THREE.PointLight(0x38bdf8, 1.8, 10);
    rimLight.position.set(0, 1.8, -2.2);
    scene.add(rimLight);

    const statusGlow = new THREE.PointLight(0x22c55e, 0.8, 5);
    statusGlow.position.set(0, -0.3, 1.6);
    scene.add(statusGlow);

    // Materials
    const skinMat = new THREE.MeshPhysicalMaterial({
      color: 0xd9a077,
      roughness: 0.52,
      metalness: 0.02,
      clearcoat: 0.12,
      clearcoatRoughness: 0.65
    });
    const lipMat = new THREE.MeshStandardMaterial({ color: 0xa85b52, roughness: 0.45 });
    const hairMat = new THREE.MeshStandardMaterial({ color: 0x1e2430, roughness: 0.85 });
    const suitMat = new THREE.MeshStandardMaterial({ color: 0x1e293b, roughness: 0.55, metalness: 0.15 });
    const trimMat = new THREE.MeshStandardMaterial({ color: 0x3b82f6, roughness: 0.35, metalness: 0.4 });
    const collarMat = new THREE.MeshStandardMaterial({ color: 0x475569, roughness: 0.4, metalness: 0.6 });
    const scleraMat = new THREE.MeshStandardMaterial({ color: 0xf8fafc, roughness: 0.15 });
    const irisMat = new THREE.MeshStandardMaterial({ color: 0x2563eb, roughness: 0.25 });
    const pupilMat = new THREE.MeshStandardMaterial({ color: 0x050505, roughness: 0.1 });

    // Root Rig
    const root = new THREE.Group();
    if (isSleepMode) {
      root.rotation.x = -0.38;
      root.position.y = -0.15;
    }
    scene.add(root);

    // Torso / Astronaut Suit
    const torsoGroup = new THREE.Group();
    root.add(torsoGroup);

    const chest = new THREE.Mesh(new THREE.SphereGeometry(0.95, 32, 24), suitMat);
    chest.scale.set(1.08, 0.85, 0.62);
    chest.position.set(0, -0.78, -0.05);
    torsoGroup.add(chest);

    const collar = new THREE.Mesh(new THREE.TorusGeometry(0.42, 0.08, 16, 36), collarMat);
    collar.rotation.x = Math.PI / 2 - 0.12;
    collar.position.set(0, -0.22, 0.03);
    torsoGroup.add(collar);

    const chestBeacon = new THREE.Mesh(
      new THREE.BoxGeometry(0.24, 0.14, 0.06),
      new THREE.MeshStandardMaterial({ color: 0x0f172a, emissive: 0x22c55e, emissiveIntensity: 0.9 })
    );
    chestBeacon.position.set(0, -0.58, 0.53);
    torsoGroup.add(chestBeacon);

    // Shoulder stripes
    [-1, 1].forEach(s => {
      const stripe = new THREE.Mesh(new THREE.BoxGeometry(0.28, 0.06, 0.35), trimMat);
      stripe.position.set(s * 0.68, -0.45, 0.05);
      stripe.rotation.z = -s * 0.35;
      torsoGroup.add(stripe);
    });

    // Neck
    const neck = new THREE.Mesh(new THREE.CylinderGeometry(0.22, 0.26, 0.42, 24), skinMat);
    neck.position.set(0, -0.05, -0.02);
    torsoGroup.add(neck);

    // Head Pivot
    const headPivot = new THREE.Group();
    headPivot.position.set(0, 0.15, 0.02);
    torsoGroup.add(headPivot);

    // Sculpted Cranium + Cheek/Jaw
    const cranium = new THREE.Mesh(new THREE.SphereGeometry(0.48, 36, 32), skinMat);
    cranium.scale.set(0.92, 1.08, 0.98);
    cranium.position.set(0, 0.42, 0);
    headPivot.add(cranium);

    const jaw = new THREE.Mesh(new THREE.SphereGeometry(0.36, 28, 24), skinMat);
    jaw.scale.set(0.92, 0.85, 0.92);
    jaw.position.set(0, 0.22, 0.06);
    headPivot.add(jaw);

    const chin = new THREE.Mesh(new THREE.SphereGeometry(0.14, 20, 16), skinMat);
    chin.scale.set(1.1, 0.8, 0.9);
    chin.position.set(0, 0.06, 0.29);
    headPivot.add(chin);

    // Cheekbones
    [-1, 1].forEach(s => {
      const cheek = new THREE.Mesh(new THREE.SphereGeometry(0.15, 18, 16), skinMat);
      cheek.scale.set(1.0, 0.75, 0.85);
      cheek.position.set(s * 0.21, 0.29, 0.31);
      headPivot.add(cheek);

      // Ears
      const ear = new THREE.Mesh(new THREE.SphereGeometry(0.09, 16, 14), skinMat);
      ear.scale.set(0.45, 1.1, 0.7);
      ear.position.set(s * 0.44, 0.38, -0.02);
      headPivot.add(ear);
    });

    // Nose bridge + tip
    const noseBridge = new THREE.Mesh(new THREE.BoxGeometry(0.08, 0.22, 0.12), skinMat);
    noseBridge.position.set(0, 0.37, 0.43);
    noseBridge.rotation.x = -0.22;
    headPivot.add(noseBridge);

    const noseTip = new THREE.Mesh(new THREE.SphereGeometry(0.065, 18, 16), skinMat);
    noseTip.scale.set(1.1, 0.85, 1.0);
    noseTip.position.set(0, 0.28, 0.48);
    headPivot.add(noseTip);

    // Hair / Crew Cap
    const hair = new THREE.Mesh(new THREE.SphereGeometry(0.495, 32, 24, 0, Math.PI * 2, 0, Math.PI * 0.54), hairMat);
    hair.scale.set(0.93, 1.06, 1.0);
    hair.position.set(0, 0.44, -0.03);
    hair.rotation.x = -0.22;
    headPivot.add(hair);

    // Eyes + Articulated Eyelids + Eyebrows
    const eyes = [];
    const upperLids = [];
    const lowerLids = [];
    const brows = [];

    [-1, 1].forEach(s => {
      const eyeGroup = new THREE.Group();
      eyeGroup.position.set(s * 0.165, 0.41, 0.38);
      headPivot.add(eyeGroup);

      const eyeball = new THREE.Group();
      eyeGroup.add(eyeball);

      const sclera = new THREE.Mesh(new THREE.SphereGeometry(0.075, 22, 18), scleraMat);
      eyeball.add(sclera);

      const iris = new THREE.Mesh(new THREE.SphereGeometry(0.042, 18, 14), irisMat);
      iris.scale.set(1, 1, 0.4);
      iris.position.z = 0.056;
      eyeball.add(iris);

      const pupil = new THREE.Mesh(new THREE.SphereGeometry(0.021, 14, 12), pupilMat);
      pupil.scale.set(1, 1, 0.4);
      pupil.position.z = 0.068;
      eyeball.add(pupil);

      const uLid = new THREE.Mesh(
        new THREE.SphereGeometry(0.083, 20, 14, 0, Math.PI * 2, 0, Math.PI * 0.52),
        skinMat
      );
      uLid.rotation.x = -0.35;
      eyeGroup.add(uLid);

      const lLid = new THREE.Mesh(
        new THREE.SphereGeometry(0.082, 20, 14, 0, Math.PI * 2, Math.PI * 0.52, Math.PI * 0.48),
        skinMat
      );
      lLid.rotation.x = 0.25;
      eyeGroup.add(lLid);

      const brow = new THREE.Mesh(new THREE.BoxGeometry(0.14, 0.028, 0.04), hairMat);
      brow.position.set(s * 0.17, 0.52, 0.41);
      brow.rotation.z = -s * 0.06;
      headPivot.add(brow);

      eyes.push(eyeball);
      upperLids.push(uLid);
      lowerLids.push(lLid);
      brows.push(brow);
    });

    // Lips / Mouth
    const upperLip = new THREE.Mesh(new THREE.CapsuleGeometry(0.025, 0.11, 8, 12), lipMat);
    upperLip.rotation.z = Math.PI / 2;
    upperLip.position.set(0, 0.17, 0.42);
    headPivot.add(upperLip);

    const lowerLip = new THREE.Mesh(new THREE.CapsuleGeometry(0.026, 0.10, 8, 12), lipMat);
    lowerLip.rotation.z = Math.PI / 2;
    lowerLip.position.set(0, 0.135, 0.41);
    headPivot.add(lowerLip);

    // Lightweight EEG Headband + 4 Glowing Electrodes (Fp1, Fp2, Fz, Pz)
    const band = new THREE.Mesh(new THREE.TorusGeometry(0.46, 0.016, 12, 48), collarMat);
    band.rotation.x = Math.PI / 2 - 0.18;
    band.position.set(0, 0.59, 0.01);
    headPivot.add(band);

    const elecSpecs = [
      { pos: [-0.18, 0.59, 0.41], color: 0x38bdf8 }, // Fp1
      { pos: [ 0.18, 0.59, 0.41], color: 0x22c55e }, // Fp2
      { pos: [ 0.00, 0.78, 0.30], color: 0xf59e0b }, // Fz
      { pos: [ 0.00, 0.90, -0.18], color: 0xc084fc } // Pz
    ];
    const electrodes = elecSpecs.map(sp => {
      const m = new THREE.MeshStandardMaterial({
        color: sp.color, emissive: sp.color, emissiveIntensity: 1.2, roughness: 0.2
      });
      const disc = new THREE.Mesh(new THREE.CylinderGeometry(0.036, 0.036, 0.025, 18), m);
      disc.position.set(sp.pos[0], sp.pos[1], sp.pos[2]);
      disc.rotation.x = Math.PI / 3;
      headPivot.add(disc);
      return disc;
    });

    // Resize handler
    function resizeIfNeeded() {
      const cw = container.clientWidth;
      const ch = container.clientHeight;
      if (cw > 0 && ch > 0 && (cw !== w || ch !== h)) {
        renderer.setSize(cw, ch);
        camera.aspect = cw / ch;
        camera.updateProjectionMatrix();
      }
    }

    function update(opts) {
      resizeIfNeeded();
      const t = performance.now() / 1000;

      // Smooth breathing chest motion
      const breath = opts.apnea ? 0 : Math.sin(t * (opts.rr / 60) * Math.PI * 2);
      torsoGroup.position.y = breath * 0.018;
      chest.scale.z = 0.62 + breath * 0.025;

      // Head pose (nodding when drowsy, micro-motion when alert)
      const targetPitch = (opts.nodY || 0) * 0.42 + (isSleepMode ? 0.18 : Math.sin(t * 0.8) * 0.03);
      const targetYaw = isSleepMode ? Math.sin(t * 0.3) * 0.08 : Math.sin(t * 0.55) * 0.16;
      headPivot.rotation.x += (targetPitch - headPivot.rotation.x) * 0.1;
      headPivot.rotation.y += (targetYaw - headPivot.rotation.y) * 0.08;
      headPivot.rotation.z = opts.roll || 0;

      // Eyelid articulation (0 = closed, 1 = wide open)
      const open = Math.max(0, Math.min(1, opts.eyeOpen));
      const uRot = -0.35 - open * 0.85; // open lifts upper lid back
      const lRot = 0.25 + open * 0.45;
      upperLids.forEach(l => { l.rotation.x += (uRot - l.rotation.x) * 0.35; });
      lowerLids.forEach(l => { l.rotation.x += (lRot - l.rotation.x) * 0.35; });

      // Eye saccades (awake scan vs REM rapid eye movement)
      eyes.forEach(eyeball => {
        if (opts.rem) {
          eyeball.rotation.y = Math.sin(t * 16) * 0.35;
          eyeball.rotation.x = Math.cos(t * 11) * 0.15;
        } else {
          eyeball.rotation.y = Math.sin(t * 0.9) * 0.12;
          eyeball.rotation.x = 0;
        }
      });

      // Eyebrow furrow on overload
      brows.forEach((b, idx) => {
        const s = idx === 0 ? -1 : 1;
        b.position.y = opts.overload ? 0.495 : 0.525;
        b.rotation.z = opts.overload ? s * 0.18 : -s * 0.06;
      });

      // Mouth (gasp on apnea)
      lowerLip.position.y = opts.apnea ? 0.09 : 0.135;

      // Status glow
      const col = new THREE.Color(opts.alertColor || 0x22c55e);
      statusGlow.color.copy(col);
      chestBeacon.material.emissive.copy(col);

      // Pulse EEG electrodes
      electrodes.forEach((el, i) => {
        el.material.emissiveIntensity = 0.7 + 0.6 * Math.sin(t * (3 + i * 1.7));
      });

      renderer.render(scene, camera);
    }

    return { update };
  }

  global.createCaptain3D = createCaptain3D;
})(window);
