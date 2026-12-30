import mark from "@/assets/netbird.png";

export function NetBirdIcon({ className }: { className?: string }) {
  return (
    <span
      aria-hidden
      className={className}
      style={{ backgroundColor: "currentColor", mask: `url(${mark}) center / contain no-repeat` }}
    />
  );
}
