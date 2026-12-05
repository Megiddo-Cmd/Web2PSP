import './globals.css';

export const metadata = {
  title: 'Web2PSP 포팅 신청',
  description: '비상업적 프로젝트를 오프라인 PSP 포팅 대상으로 접수합니다.',
  robots: { index: false, follow: false },
};

export default function RootLayout({ children }) {
  return (
    <html lang="ko">
      <body>{children}</body>
    </html>
  );
}
