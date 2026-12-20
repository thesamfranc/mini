import still from "./jetkvm-device-still.webp?inline";
import mini from "./jetkvm-mini-render.webp?inline";
import device from "./jetkvm-render.webp?inline";
import mark from "./logo-blue.svg?raw";

function product(photo: string, width: number, height: number, transform: string) {
  const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="${width}" height="${height}" viewBox="0 0 ${width} ${height}">
    <image width="${width}" height="${height}" href="${photo}"/>
    <g transform="${transform}">${mark}</g>
    ${height === 787 ? `<g transform="translate(255 65) scale(1.3 .49)">${mark}</g>` : ""}
  </svg>`;
  return "data:image/svg+xml;charset=utf-8," + encodeURIComponent(svg);
}

const embedded = import.meta.env.MODE === "device";
export const MiniRender = product(mini, 800, 791, "translate(158 167) scale(1.19)");
export const DeviceImage = embedded
  ? MiniRender
  : product(still, 720, 720, "translate(414 254) rotate(-60) scale(.5 .56) translate(-32 -32)");
export const JetKVMRender = embedded
  ? MiniRender
  : product(device, 800, 787, "translate(143 272) scale(1.04 .95)");
