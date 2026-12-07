import { useId } from "react";

const suits = { c: "clubs", d: "diamonds", h: "hearts", s: "spades" };
const ranks: Record<string, string> = {
  A: "Ace",
  "2": "Two",
  "3": "Three",
  "4": "Four",
  "5": "Five",
  "6": "Six",
  "7": "Seven",
  "8": "Eight",
  "9": "Nine",
  T: "Ten",
  J: "Jack",
  Q: "Queen",
  K: "King",
};
const positions: Record<string, [number, number][]> = {
  "2": [
    [50, 40],
    [50, 100],
  ],
  "3": [
    [50, 38],
    [50, 70],
    [50, 102],
  ],
  "4": [
    [34, 40],
    [66, 40],
    [34, 100],
    [66, 100],
  ],
  "5": [
    [34, 40],
    [66, 40],
    [50, 70],
    [34, 100],
    [66, 100],
  ],
  "6": [
    [34, 38],
    [66, 38],
    [34, 70],
    [66, 70],
    [34, 102],
    [66, 102],
  ],
  "7": [
    [34, 38],
    [66, 38],
    [50, 53],
    [34, 70],
    [66, 70],
    [34, 102],
    [66, 102],
  ],
  "8": [
    [34, 38],
    [66, 38],
    [50, 53],
    [34, 70],
    [66, 70],
    [50, 87],
    [34, 102],
    [66, 102],
  ],
  "9": [
    [34, 37],
    [66, 37],
    [34, 59],
    [66, 59],
    [50, 70],
    [34, 81],
    [66, 81],
    [34, 103],
    [66, 103],
  ],
  T: [
    [34, 37],
    [66, 37],
    [50, 48],
    [34, 59],
    [66, 59],
    [34, 81],
    [66, 81],
    [50, 92],
    [34, 103],
    [66, 103],
  ],
};

function Suit({
  suit,
  x,
  y,
  size = 17,
  upsideDown = false,
  color,
}: {
  suit: string;
  x: number;
  y: number;
  size?: number;
  upsideDown?: boolean;
  color: string;
}) {
  return (
    <g
      transform={`${upsideDown ? `rotate(180 ${x} ${y}) ` : ""}translate(${x - size / 2} ${y - (size * 13) / 24}) scale(${size / 24})`}
      fill={color}
    >
      {suit === "h" ? (
        <path d="M12 25C9 22 0 16 0 8C0-1 9-2 12 5C15-2 24-1 24 8C24 16 15 22 12 25Z" />
      ) : suit === "d" ? (
        <path d="M12 0 24 13 12 26 0 13Z" />
      ) : suit === "c" ? (
        <>
          <circle cx="12" cy="6" r="6" />
          <circle cx="6" cy="15" r="6" />
          <circle cx="18" cy="15" r="6" />
          <path d="M10 13H14L17 26H7Z" />
        </>
      ) : (
        <path d="M12 0C9 5 0 10 0 16C0 23 8 24 11 19L8 26H16L13 19C16 24 24 23 24 16C24 10 15 5 12 0Z" />
      )}
    </g>
  );
}

function Court({
  rank,
  suit,
  color,
}: {
  rank: string;
  suit: string;
  color: string;
}) {
  const half = (
    <>
      <path d="M27 70 37 60 50 57 63 60 73 70Z" fill={color} />
      <path
        d="M34 70 39 60 50 67 61 60 66 70"
        fill="#294d68"
        stroke="#c6a55c"
        strokeWidth="1.4"
      />
      <path d="M46 57H54V63L50 67 46 63Z" fill="#e9c39e" />
      <ellipse
        cx="50"
        cy="47"
        rx="9"
        ry="12"
        fill="#ecc9a5"
        stroke="#916747"
        strokeWidth=".8"
      />
      <path
        d="M41 48V43Q42 35 50 35Q59 36 59 45V51L56 48V40L44 42V49Z"
        fill="#65412d"
      />
      {rank === "J" ? (
        <path
          d="M37 39Q40 26 55 30L62 38 57 41 42 40Z"
          fill="#294d68"
          stroke="#c6a55c"
          strokeWidth="1.4"
        />
      ) : (
        <path
          d="M40 39 38 29 45 33 50 26 55 33 62 29 60 39Z"
          fill="#d5b261"
          stroke="#896b2c"
          strokeWidth="1"
        />
      )}
      <path
        d="M45 47H47M53 47H55M50 48 49 52 51 52M47 55Q50 57 53 55"
        fill="none"
        stroke="#68452f"
        strokeWidth="1"
        strokeLinecap="round"
      />
      {rank === "K" && (
        <path
          d="M43 53 46 60 50 62 54 60 57 53 53 55 50 54 47 55Z"
          fill="#65412d"
        />
      )}
      <path d="M30 66 33 61M67 61 70 66" stroke="#e9c876" strokeWidth="2" />
    </>
  );
  return (
    <g>
      <rect
        x="25"
        y="26"
        width="50"
        height="88"
        rx="2"
        fill="#f2e6cb"
        stroke="#c6a55c"
      />
      {half}
      <g transform="rotate(180 50 70)">{half}</g>
      <path d="M26 70H74" stroke="#c6a55c" strokeWidth="2" />
      <Suit suit={suit} x={32} y={48} size={8} color={color} />
      <Suit suit={suit} x={68} y={92} size={8} color={color} upsideDown />
    </g>
  );
}

/** Draws only the public view's card value. null is always an opaque back. */
export default function PlayingCard({ value }: { value: string | null }) {
  const id = useId().replace(/:/g, "");
  const rank = value?.[0] || "",
    suit = value?.[1] || "";
  const face = Boolean(value?.length === 2 && ranks[rank] && suit in suits);
  const color = suit === "d" || suit === "h" ? "#b72d3d" : "#192c38";
  const label = face
    ? `${ranks[rank]} of ${suits[suit as keyof typeof suits]}`
    : "Hidden card";
  const corner = (
    <g fill={color}>
      <text
        x="8"
        y="26"
        fontFamily="Georgia, serif"
        fontWeight="bold"
        fontSize={rank === "T" ? 22 : 26}
      >
        {rank === "T" ? "10" : rank}
      </text>
      <Suit suit={suit} x={17} y={39} size={13} color={color} />
    </g>
  );
  return (
    <svg
      className={`playing-card ${face ? "card-face" : "card-back"}`}
      viewBox="0 0 100 140"
      role="img"
      aria-label={label}
      data-face={face ? "front" : "back"}
      focusable="false"
    >
      <defs>
        <linearGradient id={`paper${id}`} x1="0" y1="0" x2=".8" y2="1">
          <stop stopColor="#fffef9" />
          <stop offset="1" stopColor="#e9eeea" />
        </linearGradient>
        <pattern
          id={`weave${id}`}
          width="12"
          height="12"
          patternUnits="userSpaceOnUse"
        >
          <path
            d="M6 0 12 6 6 12 0 6Z"
            fill="none"
            stroke="#bbd4cb"
            strokeOpacity=".3"
            strokeWidth=".8"
          />
        </pattern>
      </defs>
      <rect
        x="1"
        y="1"
        width="98"
        height="138"
        rx="7"
        fill={face ? `url(#paper${id})` : "#eef1e8"}
        stroke="#d5ddd8"
        strokeWidth="1.5"
      />
      {face ? (
        <>
          {corner}
          <g transform="rotate(180 50 70)">{corner}</g>
          {rank === "A" ? (
            <Suit suit={suit} x={50} y={72} size={34} color={color} />
          ) : ["J", "Q", "K"].includes(rank) ? (
            <Court rank={rank} suit={suit} color={color} />
          ) : (
            positions[rank]?.map(([x, y], i) => (
              <Suit
                key={i}
                suit={suit}
                x={x}
                y={y}
                size={rank === "9" || rank === "T" ? 14 : 17}
                upsideDown={y > 70}
                color={color}
              />
            ))
          )}
        </>
      ) : (
        <>
          <rect x="6" y="6" width="88" height="128" rx="4" fill="#194653" />
          <rect
            x="8"
            y="8"
            width="84"
            height="124"
            rx="3"
            fill={`url(#weave${id})`}
            stroke="#94b4af"
            strokeWidth=".7"
          />
          <path
            d="M50 39 77 70 50 101 23 70Z"
            fill="#194653"
            stroke="#d1b773"
            strokeWidth="1.2"
          />
          <circle
            cx="50"
            cy="70"
            r="22"
            fill="#194653"
            stroke="#d1b773"
            strokeWidth="1"
          />
          <Suit suit="s" x={50} y={70} size={24} color="#d8c18a" />
        </>
      )}
    </svg>
  );
}
