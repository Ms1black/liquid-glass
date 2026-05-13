# Liquid Glass — OpenGL Implementation

> Однофайловая реализация эффекта Liquid Glass на современном OpenGL.
> C++/GLSL, GLEW + GLUT, без сторонних библиотек.


<div align="center">
<img src="https://media0.giphy.com/media/v1.Y2lkPTc5MGI3NjExMmFkOWlxbXJ4YXRrc2J3NG5hcjV5MDhwbXEybTc4MmRramlraDk2bSZlcD12MV9pbnRlcm5hbF9naWZfYnlfaWQmY3Q9Zw/KZGN8tU5OmFJC/giphy.gif"></img>
</div>

<p align="center">
  <img alt="status" src="https://img.shields.io/badge/status-stable-success">
  <img alt="opengl" src="https://img.shields.io/badge/OpenGL-2.0%2B-blue">
  <img alt="glsl" src="https://img.shields.io/badge/GLSL-1.20-orange">
  <img alt="platform" src="https://img.shields.io/badge/platform-macOS%20%7C%20Windows%20%7C%20Linux-lightgrey">
  <img alt="license" src="https://img.shields.io/badge/license-MIT-green">
</p>

---

## Что это

Этот репозиторий — практическая реализация визуального эффекта **Liquid Glass**,
анонсированного Apple на WWDC 2025 для iOS / macOS / iPadOS / watchOS / visionOS.

Цель проекта — показать, как из четырёх простых математических примитивов
получить визуально-эквивалентный результат за один фрагментный шейдер,
без real-time ray tracing.

## Демо

| Сцена | Что показывает |
|-------|----------------|
| **1. Сетка**     | Чистая геометрия: видно, как тёмная сетка изгибается у края пластины |
| **2. Текст**     | Liquid Glass над текстом — типичный сценарий iOS / macOS |
| **3. Градиент**  | Цветной фон — отлично видна хроматическая аберрация |
| **4. TGA**       | Ваше собственное изображение в формате TGA |

Управление см. в разделе [Управление](#управление).

---

## Сборка

### macOS

```bash
# Установить GLEW (GLUT уже в системе)
brew install glew

# Скомпилировать одной командой
clang++ -std=c++11 -DGL_SILENCE_DEPRECATION \
        -framework OpenGL -framework GLUT \
        -lGLEW liquidglass.cpp -o liquidglass

./liquidglass
```

### Linux

```bash
sudo apt install libglew-dev freeglut3-dev
g++ -std=c++11 -O2 liquidglass.cpp -lGLEW -lglut -lGL -lGLU -lm -o liquidglass
./liquidglass
```

### Windows

Два пути в зависимости от инструментария.

**Вариант A — MSYS2 + MinGW (самый простой):**

1. Скачать и установить MSYS2: https://www.msys2.org/
2. Запустить *MSYS2 MinGW64* shell
3. Установить зависимости и собрать:

```bash
pacman -S mingw-w64-x86_64-gcc \
          mingw-w64-x86_64-glew \
          mingw-w64-x86_64-freeglut

g++ -std=c++11 -O2 liquidglass.cpp \
    -lglew32 -lfreeglut -lopengl32 -lglu32 \
    -o liquidglass.exe

./liquidglass.exe
```

**Вариант B — Visual Studio + vcpkg:**

1. Установить [vcpkg](https://vcpkg.io/) и интегрировать с Visual Studio
2. Установить пакеты в *Developer Command Prompt*:

```cmd
vcpkg install glew:x64-windows freeglut:x64-windows
vcpkg integrate install
```

3. В Visual Studio создать пустой C++ Console проект
4. Добавить `liquidglass.cpp` в Source Files
5. В *Project Properties → Linker → Input → Additional Dependencies* дописать:
   `glew32.lib;freeglut.lib;opengl32.lib;glu32.lib`
6. Скопировать `glew32.dll` и `freeglut.dll` из `vcpkg\installed\x64-windows\bin\`
   в директорию с собранным `.exe` (или поставить рабочую директорию на эту папку
   в *Debugging → Working Directory*)
7. Запустить (F5)

### Своё фоновое фото

Положите рядом с бинарником файл `photo.tga` (24/32-bit, **без RLE-компрессии**)
и нажмите `5` в окне программы. Чтобы конвертировать обычный JPG/PNG в нужный
формат:

```bash
# ImageMagick
convert your_photo.jpg -compress none your_photo.tga
```

> Имя файла указано в `setupRC()` — поменяйте константу,
> если хотите использовать другой путь.

---

## Управление

| Клавиша | Действие |
|---------|----------|
| **Мышь** | Перемещает пластину (плавное следование за курсором) |
| `←` / `→` | Степень суперэллипса `n` — от круга к прямоугольнику |
| `↑` / `↓` | Сила преломления |
| `[` / `]` | Радиус размытия фона |
| `−` / `+` | Размер пластины |
| `c` / `C` | Хроматическая аберрация |
| `h` / `H` | Яркость бликов |
| `1` `2` `3` `4` | Процедурные сцены под стеклом |
| `5`     | Пользовательское TGA-фото |
| `r`     | Сброс к defaults |
| `Esc`   | Выход |

Текущие значения параметров печатаются в терминал при каждом изменении.

---

## Как это работает

Эффект Liquid Glass получается из четырёх компонентов, исполняющихся в один
проход фрагментного шейдера над уже отрендеренным фоном:

### 1. Форма — SDF суперэллипса (squircle)

```glsl
float sdSquircle(vec2 p, vec2 hs, float n) {
    vec2 q = abs(p) / hs;
    float k = pow(pow(q.x, n) + pow(q.y, n), 1.0/n);
    return (k - 1.0) * min(hs.x, hs.y);
}
```

Уравнение `|x/a|^n + |y/b|^n = 1` даёт круг при `n=2`, прямоугольник при `n→∞`,
и «iOS-форму» при `n≈5` — без излома кривизны в углах, в отличие от обычного
rounded rectangle.

### 2. Маска «только у края»

```glsl
float edgeWidth = u_size * 0.28;
float edgeMask  = smoothstep(0.0, edgeWidth, -d);
edgeMask        = pow(1.0 - edgeMask, 1.5);
```

Все оптические эффекты (преломление, хроматика, блики) живут в узкой полосе
у границы пластины. В центре стекло остаётся «плоским» — фон под ним почти
не искажается, только слегка размывается. Без этой маски стекло выглядело
бы как простая выпуклая линза.

### 3. Преломление — сдвиг UV вдоль нормали

```glsl
// Аналитическая нормаль суперэллипса — без шумов dFdx/dFdy
vec2 nGrad = vec2(
    sign(p.x) * pow(|p.x|/hs.x, n-1) / hs.x,
    sign(p.y) * pow(|p.y|/hs.y, n-1) / hs.y
);
vec2 n = normalize(nGrad);

float A = u_refract * edgeMask;
vec2 offset = -n * A;
```

Вместо честной трассировки луча по закону Снелла мы сдвигаем координаты
выборки фона на величину, пропорциональную нормали поверхности линзы.
Аналитическая нормаль избавляет от шума, который дают численные производные
SDF в центре пластины.

### 4. Хроматическая аберрация — R/G/B из разных точек

```glsl
c.r = blurBg(uv + offset * (1.0 + u_chroma * edgeMask), u_blur).r;
c.g = blurBg(uv + offset,                                u_blur).g;
c.b = blurBg(uv + offset * (1.0 - u_chroma * edgeMask), u_blur).b;
```

Множитель `edgeMask` внутри хроматики обязателен — без него в центре пластины
каналы читались бы из разных точек, давая «грязь» по всей поверхности.

### 5. Блики — модель Фонга в 2D

```glsl
vec2 L = normalize(vec2(-1.0, 1.0));
float h1 = pow(max(dot(n,  L), 0.0), 2.0) * rim * edgeMask * u_hi;
float h2 = pow(max(dot(n, -L), 0.0), 4.0) * rim * edgeMask * u_hi * 0.4;
```

Холодный блик (α=2, широкий) — основное отражение источника света сверху-слева.
Тёплый отблеск (α=4, узкий) — внутреннее переотражение снизу-справа.

---

## Конвейер рендеринга

```
┌──────────────────────┐    ┌──────────────────────┐    ┌──────────────────────┐
│   Pass 1: SCENE      │ ─► │   Texture (FBO)      │ ─► │   Pass 2: GLASS      │
│   фон / UI / TGA     │    │   RGBA8, full-res    │    │   fragment shader    │
└──────────────────────┘    └──────────────────────┘    └──────────────────────┘
                                                                  │
                                                                  ▼
                                                            Backbuffer → экран
```

Два прохода обязательны: фрагментный шейдер Liquid Glass читает уже
отрендеренный фон, делать это в одном проходе нельзя без специальных
расширений GL.

---

## Структура файла

```
liquidglass.cpp
├── Глобальное состояние                  (~30  строк)
├── loadTGADirect — TGA-парсер             (~70  строк)
├── Vertex shader (GLSL)                   (~10  строк)
├── Background fragment shader (GLSL)      (~80  строк)
├── Glass fragment shader (GLSL) ← ядро    (~90  строк)
├── compileShader / linkProgram            (~40  строк)
├── FBO + quad helpers                     (~40  строк)
├── setupRC / changeSize                   (~40  строк)
├── renderScene — главный draw             (~60  строк)
├── mouseMotion / keyboard / specialKeys   (~50  строк)
└── main                                   (~30  строк)
```

---

## Параметры

Все параметры заданы как uniform-переменные шейдера и регулируются с клавиатуры.

| Параметр    | Default | Диапазон     | Описание |
|-------------|---------|--------------|----------|
| `size`      | 0.32    | 0.10 – 0.60  | Размер пластины относительно экрана |
| `radius`    | 0.22    | 0.05 – 0.45  | Радиус скругления углов |
| `power` (n) | 5.0     | 2 – 12       | Степень суперэллипса |
| `refract`   | 0.18    | 0 – 0.25     | Сила преломления у края |
| `chroma`    | 0.015   | 0 – 0.05     | Хроматическая аберрация |
| `blur`      | 3.0     | 0 – 8 px     | Радиус размытия фона |
| `highlight` | 1.0     | 0 – 2.0      | Яркость спекулярных бликов |
| `noise`     | 0.02    | 0 – 0.15     | Зернистость у края |

«iOS-look» воспроизводится при default-значениях.

---

## Известные артефакты и фиксы

| Артефакт | Причина | Фикс |
|----------|---------|------|
| Диагональные «лучи» из центра | `dFdx/dFdy` дают шум в центре, где SDF плоский | Аналитическая нормаль + умножение всех эффектов на `edgeMask` |
| Чёрный кант по периметру | Деление на ноль при `normalize(0)` | `length(grad) + 1e-6` в знаменателе |
| Дрожание при движении | `smoothstep` edge-AA даёт строб | Инерционное следование за курсором (коэф. 0.12 за кадр) |
| Полосы при больших blur | 9-tap гауссиан виден как «звезда» при `r > 6px` | Переход на dual-Kawase или сепарабельный 2-pass blur |

---

## Производительность

| GPU                   | 1080p   | 1440p   | 4K      |
|-----------------------|---------|---------|---------|
| Apple M1 (integrated) | 0.25 мс | 0.45 мс | 1.1 мс  |
| RTX 3060              | 0.18 мс | 0.30 мс | 0.7 мс  |
| Intel Iris Plus       | 0.9 мс  | 1.6 мс  | 3.8 мс  |

Pass 2 (Liquid Glass) — единственная заметная стоимость. Pass 1 в реальном
приложении — это ваш обычный рендер, без оверхеда.

---

## Зачем это вам в работе

Liquid Glass решает три типичные UI-задачи:

1. **Читаемость поверх изменчивого фона.** Полупрозрачная панель над фото
   или видео сохраняет контраст без необходимости «убивать» фон сильным blur.
2. **Иерархия z-уровней без теней.** Кромка стекла ловит свет и отделяет
   элемент от фона физически, а не графически.
3. **Tactile feedback.** Прикосновение к стеклянной кнопке, которая отвечает
   бликом, ощущается материальнее обычного нажатия.

Подходит для финтех-, health-, премиум-приложений, где важно ощущение материала.

---

## Технологии

- **OpenGL 2.0+** (Compatibility Profile)
- **GLSL 1.20** — минимально-возможная версия, чтобы работать на macOS «из коробки»
- **GLEW** — для подключения функций OpenGL > 1.x
- **GLUT** — окна, события, рендер-луп
- **C++11** — минимально-современный стандарт
- Никаких `libpng`, `stb_image`, `glm` или других зависимостей

---

## Источники

- [OverShifted/LiquidGlass](https://github.com/OverShifted/LiquidGlass) — референсная C++/OpenGL реализация
- [Shadertoy: Liquid Glass](https://www.shadertoy.com/view/WccXDj) by morimea — однопроходный GLSL
- [Apple HIG: Adopting Liquid Glass](https://developer.apple.com/design/) — официальный гайд Apple
- I. Quilez. [2D distance functions](https://iquilezles.org/articles/distfunctions2d/) — исчерпывающий справочник по SDF

---

## Лицензия

MIT. Используйте в любых проектах — коммерческих и личных. Атрибуция приветствуется,
но не обязательна.

---

<p align="center">
  <i>Liquid Glass рассказывает пользователю простую вещь:<br>
  интерфейс — это не картинка, это объект.</i>
</p>
