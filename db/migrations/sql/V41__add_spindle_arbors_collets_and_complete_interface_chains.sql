-- V41: добавляет spindle arbors, недостающие цанги,
-- обновляет object_interface_binding (CHECK + функции) для поддержки spindle-типов,
-- создаёт полные логические цепочки: инструмент → оснастка → шпиндель станка

-- ============================================================
-- Part 1: spindle_arbor_catalog — оправки (6 шт., таблица была пуста)
-- ============================================================

INSERT INTO public.spindle_arbor_catalog (
    name,
    child_type_id,
    arbor_type,
    manufacturer_code,
    coolant_through,
    overall_length_mm,
    body_diameter_mm,
    mounting_diameter_mm,
    arbor_length_mm,
    pilot_diameter_mm,
    drive_key_count,
    drive_key_width_mm,
    qty_on_stock,
    qty_in_use,
    notes,
    is_deleted
) VALUES
    ('Оправка для насадных фрез HSK63A D22 L60', 28001, 'shell_mill_arbor', 'SMA-HSK63A-22-60', true, 60.000, 48.000, 22.000, 30.000, 22.000, 2, 7.000, 3, 1, 'Под фрезы D32-D63 с посадочным D22', false),
    ('Оправка для насадных фрез BT40 D22 L55', 28002, 'shell_mill_arbor', 'SMA-BT40-22-55', true, 55.000, 48.000, 22.000, 28.000, 22.000, 2, 7.000, 2, 1, 'Для shell mill D40-D63 на BT40', false),
    ('Оправка для торцевых фрез BT40 D27 L45', 28003, 'face_mill_arbor', 'FMA-BT40-27-45', true, 45.000, 60.000, 27.000, 20.000, 27.000, 4, 8.000, 2, 1, 'Под торцевые фрезы D50-D100 с посадкой D27', false),
    ('Оправка для торцевых фрез HSK63A D27 L50', 28004, 'face_mill_arbor', 'FMA-HSK63A-27-50', true, 50.000, 60.000, 27.000, 22.000, 27.000, 4, 8.000, 2, 1, 'Для тяжёлых торцевых фрез D50-D125', false),
    ('Оправка для насадных фрез HSK63A D16 L40', 28005, 'shell_mill_arbor', 'SMA-HSK63A-16-40', true, 40.000, 38.000, 16.000, 20.000, 16.000, 2, 5.000, 2, 0, 'Под насадные фрезы малого диаметра D20-D32', false),
    ('Оправка для дисковой фрезы BT40 D27 L35', 28006, 'disc_mill_arbor', 'DMA-BT40-27-35', false, 35.000, 55.000, 27.000, 15.000, 27.000, 2, 7.000, 1, 0, 'Для дисковых фрез D63-D125', false);

-- ============================================================
-- Part 2: spindle_collet_catalog — недостающие цанги (5 шт.)
-- закрываем все диаметры хвостовиков фрез из V30
-- ============================================================

INSERT INTO public.spindle_collet_catalog (
    name,
    child_type_id,
    collet_type,
    manufacturer_code,
    coolant_through,
    overall_length_mm,
    body_diameter_mm,
    clamping_length_mm,
    nominal_clamping_diameter_mm,
    clamping_diameter_min_mm,
    clamping_diameter_max_mm,
    collapse_range_mm,
    collet_series,
    sealing_capable,
    qty_on_stock,
    qty_in_use,
    notes,
    is_deleted
) VALUES
    ('Цанга ER32 D6', 27010, 'er_collet', 'ER32-6', true, 40.000, 30.000, 28.000, 6.000, 5.500, 6.500, 1.000, 'ER32', false, 8, 2, 'Под хвостовики D6 в патроне ER32 HSK63A', false),
    ('Цанга ER32 D8', 27010, 'er_collet', 'ER32-8', true, 40.000, 30.000, 28.000, 8.000, 7.500, 8.500, 1.000, 'ER32', false, 8, 2, 'Под хвостовики D8 в патроне ER32 HSK63A', false),
    ('Цанга ER32 D10', 27010, 'er_collet', 'ER32-10', true, 40.000, 30.000, 30.000, 10.000, 9.000, 11.000, 1.000, 'ER32', false, 8, 2, 'Под хвостовики D10 в патроне ER32 HSK63A', false),
    ('Цанга ER32 D16', 27010, 'er_collet', 'ER32-16', true, 40.000, 30.000, 30.000, 16.000, 15.000, 16.500, 1.000, 'ER32', false, 6, 1, 'Под хвостовики D16 в патроне ER32 HSK63A', false),
    ('Цанга ER20 D4', 27011, 'er_collet', 'ER20-4', true, 32.000, 24.000, 24.000, 4.000, 3.500, 4.500, 1.000, 'ER20', false, 6, 2, 'Под хвостовики D4 в патроне ER20', false);

-- ============================================================
-- Part 3: расширяем object_interface_binding для spindle-типов
-- ============================================================

-- 3a: Обновляем CHECK constraint — добавляем spindle_tool_holder, spindle_collet,
--     spindle_arbor, spindle_adapter
ALTER TABLE public.object_interface_binding
  DROP CONSTRAINT IF EXISTS object_interface_binding_owner_object_type_chk;

ALTER TABLE public.object_interface_binding
  ADD CONSTRAINT object_interface_binding_owner_object_type_chk
    CHECK (
      owner_object_type IN (
        'milling_tool',
        'special_milling_tool',
        'drilling_tool',
        'thread_milling_tool',
        'reamer_tool',
        'countersink_tool',
        'counterbore_tool',
        'tap_tool',
        'spindle_tool_holder',
        'spindle_collet',
        'spindle_arbor',
        'spindle_adapter'
      )
    );

-- 3b: Обновляем sync_object_interface_binding_derived_fields — добавляем CASE-маппинг
CREATE OR REPLACE FUNCTION public.sync_object_interface_binding_derived_fields()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
DECLARE
  v_owner_object_type TEXT;
  v_owner_object_id BIGINT;
  v_owner_table TEXT;
  v_owner_name TEXT;
  v_owner_deleted BOOLEAN;
  v_interface_name TEXT;
  v_interface_deleted BOOLEAN;
BEGIN
  SELECT gor.object_type, gor.object_id
    INTO v_owner_object_type, v_owner_object_id
    FROM public.global_object_registry gor
   WHERE gor.global_id = NEW.owner_global_id;

  IF v_owner_object_type IS NULL OR v_owner_object_id IS NULL THEN
    RAISE EXCEPTION 'owner_global_id % is not registered in global_object_registry', NEW.owner_global_id;
  END IF;

  v_owner_table := CASE v_owner_object_type
    WHEN 'milling_tool' THEN 'milling_tool_catalog'
    WHEN 'special_milling_tool' THEN 'special_milling_tool_catalog'
    WHEN 'drilling_tool' THEN 'drilling_tool_catalog'
    WHEN 'thread_milling_tool' THEN 'thread_milling_tool_catalog'
    WHEN 'reamer_tool' THEN 'reamer_tool_catalog'
    WHEN 'countersink_tool' THEN 'countersink_tool_catalog'
    WHEN 'counterbore_tool' THEN 'counterbore_tool_catalog'
    WHEN 'tap_tool' THEN 'tap_tool_catalog'
    WHEN 'spindle_tool_holder' THEN 'spindle_tool_holder_catalog'
    WHEN 'spindle_collet' THEN 'spindle_collet_catalog'
    WHEN 'spindle_arbor' THEN 'spindle_arbor_catalog'
    WHEN 'spindle_adapter' THEN 'spindle_adapter_catalog'
    ELSE NULL
  END;

  IF v_owner_table IS NULL THEN
    RAISE EXCEPTION 'owner_global_id % points to unsupported object_type %',
      NEW.owner_global_id,
      v_owner_object_type;
  END IF;

  EXECUTE format('SELECT name, is_deleted FROM public.%I WHERE id = $1', v_owner_table)
    INTO v_owner_name, v_owner_deleted
    USING v_owner_object_id;

  IF NOT FOUND THEN
    RAISE EXCEPTION 'owner_global_id % points to missing % row id=%',
      NEW.owner_global_id,
      v_owner_object_type,
      v_owner_object_id;
  END IF;

  IF v_owner_deleted = true THEN
    RAISE EXCEPTION 'owner_global_id % points to soft-deleted % row id=%',
      NEW.owner_global_id,
      v_owner_object_type,
      v_owner_object_id;
  END IF;

  SELECT i.name, i.is_deleted
    INTO v_interface_name, v_interface_deleted
    FROM public.interface_catalog i
   WHERE i.id = NEW.interface_id;

  IF NOT FOUND THEN
    RAISE EXCEPTION 'interface_id % does not exist in interface_catalog', NEW.interface_id;
  END IF;

  IF v_interface_deleted = true THEN
    RAISE EXCEPTION 'interface_id % is soft-deleted in interface_catalog', NEW.interface_id;
  END IF;

  NEW.owner_object_type := v_owner_object_type;
  NEW.owner_name := v_owner_name;
  NEW.interface_name := v_interface_name;
  RETURN NEW;
END;
$$;

-- 3c: Обновляем is_object_interface_binding_owner_active
CREATE OR REPLACE FUNCTION public.is_object_interface_binding_owner_active(p_owner_global_id BIGINT)
RETURNS BOOLEAN
LANGUAGE plpgsql
AS $$
DECLARE
  v_owner_object_type TEXT;
  v_owner_object_id BIGINT;
  v_owner_table TEXT;
  v_owner_deleted BOOLEAN;
BEGIN
  SELECT gor.object_type, gor.object_id
    INTO v_owner_object_type, v_owner_object_id
    FROM public.global_object_registry gor
   WHERE gor.global_id = p_owner_global_id;

  IF v_owner_object_type IS NULL OR v_owner_object_id IS NULL THEN
    RETURN false;
  END IF;

  v_owner_table := CASE v_owner_object_type
    WHEN 'milling_tool' THEN 'milling_tool_catalog'
    WHEN 'special_milling_tool' THEN 'special_milling_tool_catalog'
    WHEN 'drilling_tool' THEN 'drilling_tool_catalog'
    WHEN 'thread_milling_tool' THEN 'thread_milling_tool_catalog'
    WHEN 'reamer_tool' THEN 'reamer_tool_catalog'
    WHEN 'countersink_tool' THEN 'countersink_tool_catalog'
    WHEN 'counterbore_tool' THEN 'counterbore_tool_catalog'
    WHEN 'tap_tool' THEN 'tap_tool_catalog'
    WHEN 'spindle_tool_holder' THEN 'spindle_tool_holder_catalog'
    WHEN 'spindle_collet' THEN 'spindle_collet_catalog'
    WHEN 'spindle_arbor' THEN 'spindle_arbor_catalog'
    WHEN 'spindle_adapter' THEN 'spindle_adapter_catalog'
    ELSE NULL
  END;

  IF v_owner_table IS NULL THEN
    RETURN false;
  END IF;

  EXECUTE format('SELECT is_deleted FROM public.%I WHERE id = $1', v_owner_table)
    INTO v_owner_deleted
    USING v_owner_object_id;

  IF NOT FOUND THEN
    RETURN false;
  END IF;

  RETURN coalesce(v_owner_deleted, true) = false;
END;
$$;

-- 3d: Обновляем prevent_restore_when_parent_deleted_oib
CREATE OR REPLACE FUNCTION public.prevent_restore_when_parent_deleted_oib()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
DECLARE
  v_owner_object_type TEXT;
  v_owner_object_id BIGINT;
  v_owner_table TEXT;
  v_owner_deleted BOOLEAN;
  v_interface_deleted BOOLEAN;
BEGIN
  IF NEW.is_deleted = false AND (OLD.is_deleted = true OR OLD.deleted_at IS NOT NULL) THEN
    SELECT gor.object_type, gor.object_id
      INTO v_owner_object_type, v_owner_object_id
      FROM public.global_object_registry gor
     WHERE gor.global_id = NEW.owner_global_id;

    IF v_owner_object_type IS NULL OR v_owner_object_id IS NULL THEN
      RAISE EXCEPTION 'Cannot restore object_interface_binding: owner_global_id % is not registered. Restore owner first.',
        NEW.owner_global_id;
    END IF;

    v_owner_table := CASE v_owner_object_type
      WHEN 'milling_tool' THEN 'milling_tool_catalog'
      WHEN 'special_milling_tool' THEN 'special_milling_tool_catalog'
      WHEN 'drilling_tool' THEN 'drilling_tool_catalog'
      WHEN 'thread_milling_tool' THEN 'thread_milling_tool_catalog'
      WHEN 'reamer_tool' THEN 'reamer_tool_catalog'
      WHEN 'countersink_tool' THEN 'countersink_tool_catalog'
      WHEN 'counterbore_tool' THEN 'counterbore_tool_catalog'
      WHEN 'tap_tool' THEN 'tap_tool_catalog'
      WHEN 'spindle_tool_holder' THEN 'spindle_tool_holder_catalog'
      WHEN 'spindle_collet' THEN 'spindle_collet_catalog'
      WHEN 'spindle_arbor' THEN 'spindle_arbor_catalog'
      WHEN 'spindle_adapter' THEN 'spindle_adapter_catalog'
      ELSE NULL
    END;

    IF v_owner_table IS NULL THEN
      RAISE EXCEPTION 'Cannot restore object_interface_binding: owner_global_id % points to unsupported object_type %.',
        NEW.owner_global_id,
        v_owner_object_type;
    END IF;

    EXECUTE format('SELECT is_deleted FROM public.%I WHERE id = $1', v_owner_table)
      INTO v_owner_deleted
      USING v_owner_object_id;

    IF NOT FOUND THEN
      RAISE EXCEPTION 'Cannot restore object_interface_binding: parent % row id=% is missing. Restore parent first.',
        v_owner_object_type,
        v_owner_object_id;
    END IF;

    IF v_owner_deleted = true THEN
      RAISE EXCEPTION 'Cannot restore object_interface_binding: parent % row id=% is soft-deleted. Restore parent first.',
        v_owner_object_type,
        v_owner_object_id;
    END IF;

    SELECT i.is_deleted
      INTO v_interface_deleted
      FROM public.interface_catalog i
     WHERE i.id = NEW.interface_id;

    IF NOT FOUND THEN
      RAISE EXCEPTION 'Cannot restore object_interface_binding: parent interface_catalog(id=%) is missing. Restore parent first.',
        NEW.interface_id;
    END IF;

    IF v_interface_deleted = true THEN
      RAISE EXCEPTION 'Cannot restore object_interface_binding: parent interface_catalog(id=%) is soft-deleted. Restore parent first.',
        NEW.interface_id;
    END IF;
  END IF;

  RETURN NEW;
END;
$$;

-- ============================================================
-- Part 4: object_interface_binding — полные цепочки от инструмента до шпинделя
-- ============================================================

-- 4a: Spindle tool holders → machine side (role 'in') — входят в шпиндель станка
-- 4b: Spindle tool holders → tool side (role 'out') — предоставляют зажимной интерфейс
-- 4c: Spindle arbors → machine side (role 'in')
-- 4d: Milling tools → interface (role 'in') — хвостовик входит в ...
--     (часть уже есть в V40, добавляем недостающие)

INSERT INTO public.object_interface_binding (
    owner_global_id,
    interface_id,
    role,
    is_primary,
    notes
)
-- --- Цепочка 1: HSK63A spindle ← ER32 HSK63A патрон → ER32 ← цанга ER32 D12 ← фреза D12 ---
SELECT
    sth.global_id,
    ic.id,
    'in',
    true,
    'Машинная сторона: хвостовик HSK63A входит в шпиндель'
FROM public.spindle_tool_holder_catalog sth
CROSS JOIN public.interface_catalog ic
WHERE sth.name = 'Патрон цанговый ER32 HSK63A'
  AND ic.name = 'HSK63A'

UNION ALL

SELECT
    sth.global_id,
    ic.id,
    'out',
    true,
    'Инструментальная сторона: зажим ER32 для цанг и хвостовиков'
FROM public.spindle_tool_holder_catalog sth
CROSS JOIN public.interface_catalog ic
WHERE sth.name = 'Патрон цанговый ER32 HSK63A'
  AND ic.name = 'ER32'

UNION ALL

-- --- Цепочка 2: BT40 spindle ← ER40 BT40 патрон → ER40 ← цанга ER40 D20 ← фреза D20 ---
SELECT
    sth.global_id,
    ic.id,
    'in',
    true,
    'Машинная сторона: хвостовик BT40 входит в шпиндель'
FROM public.spindle_tool_holder_catalog sth
CROSS JOIN public.interface_catalog ic
WHERE sth.name = 'Патрон цанговый ER40 BT40'
  AND ic.name = 'BT40'

UNION ALL

SELECT
    sth.global_id,
    ic.id,
    'out',
    true,
    'Инструментальная сторона: зажим ER40 для цанг и хвостовиков'
FROM public.spindle_tool_holder_catalog sth
CROSS JOIN public.interface_catalog ic
WHERE sth.name = 'Патрон цанговый ER40 BT40'
  AND ic.name = 'ER40'

UNION ALL

-- --- Цепочка 3: HSK63A ← термопатрон HSK63A D12 ← фреза D12 ---
SELECT
    sth.global_id,
    ic.id,
    'in',
    true,
    'Машинная сторона: термопатрон HSK63A в шпиндель'
FROM public.spindle_tool_holder_catalog sth
CROSS JOIN public.interface_catalog ic
WHERE sth.name = 'Патрон термоусадочный HSK63A D12'
  AND ic.name = 'HSK63A'

UNION ALL

-- --- Цепочка 4: HSK63A ← термопатрон HSK63A D6 ← фреза D6 ---
SELECT
    sth.global_id,
    ic.id,
    'in',
    true,
    'Машинная сторона: термопатрон HSK63A D6 в шпиндель'
FROM public.spindle_tool_holder_catalog sth
CROSS JOIN public.interface_catalog ic
WHERE sth.name = 'Патрон термоусадочный HSK63A D6'
  AND ic.name = 'HSK63A'

UNION ALL

-- --- Цепочка 5: HSK63A ← гидропатрон HSK63A D12 ---
SELECT
    sth.global_id,
    ic.id,
    'in',
    true,
    'Машинная сторона: гидропатрон HSK63A D12 в шпиндель'
FROM public.spindle_tool_holder_catalog sth
CROSS JOIN public.interface_catalog ic
WHERE sth.name = 'Патрон гидравлический HSK63A D12'
  AND ic.name = 'HSK63A'

UNION ALL

-- --- Цепочка 6: BT40 ← гидропатрон BT40 D20 ---
SELECT
    sth.global_id,
    ic.id,
    'in',
    true,
    'Машинная сторона: гидропатрон BT40 D20 в шпиндель'
FROM public.spindle_tool_holder_catalog sth
CROSS JOIN public.interface_catalog ic
WHERE sth.name = 'Патрон гидравлический BT40 D20'
  AND ic.name = 'BT40'

UNION ALL

-- --- Цепочка 7: BT40 ← оправка Weldon BT40 D16 ← фреза с лыской D16 ---
SELECT
    sth.global_id,
    ic.id,
    'in',
    true,
    'Машинная сторона: оправка Weldon BT40 D16'
FROM public.spindle_tool_holder_catalog sth
CROSS JOIN public.interface_catalog ic
WHERE sth.name = 'Оправка Weldon BT40 D16'
  AND ic.name = 'BT40'

UNION ALL

-- --- Цепочка 8: CAT40 ← оправка Weldon CAT40 D20 ---
SELECT
    sth.global_id,
    ic.id,
    'in',
    true,
    'Машинная сторона: оправка Weldon CAT40 D20'
FROM public.spindle_tool_holder_catalog sth
CROSS JOIN public.interface_catalog ic
WHERE sth.name = 'Оправка Weldon CAT40 D20'
  AND ic.name = 'CAT40'

UNION ALL

-- --- Цепочка 9: BT40 ← оправка shell mill BT40 D22 ← фреза торцевая D40 ---
SELECT
    sta.global_id,
    ic.id,
    'in',
    true,
    'Машинная сторона: оправка shell mill BT40 D22 → BT40 шпиндель'
FROM public.spindle_arbor_catalog sta
CROSS JOIN public.interface_catalog ic
WHERE sta.name = 'Оправка для насадных фрез BT40 D22 L55'
  AND ic.name = 'BT40'

UNION ALL

-- --- Цепочка 10: HSK63A ← оправка shell mill HSK63A D22 ← фреза торцевая D40 ---
SELECT
    sta.global_id,
    ic.id,
    'in',
    true,
    'Машинная сторона: оправка shell mill HSK63A D22 → HSK63A шпиндель'
FROM public.spindle_arbor_catalog sta
CROSS JOIN public.interface_catalog ic
WHERE sta.name = 'Оправка для насадных фрез HSK63A D22 L60'
  AND ic.name = 'HSK63A'

UNION ALL

-- --- Цепочка 11: HSK63A ← оправка face mill HSK63A D27 ← фреза торцевая D80/D100 ---
SELECT
    sta.global_id,
    ic.id,
    'in',
    true,
    'Машинная сторона: оправка face mill HSK63A D27 → HSK63A шпиндель'
FROM public.spindle_arbor_catalog sta
CROSS JOIN public.interface_catalog ic
WHERE sta.name = 'Оправка для торцевых фрез HSK63A D27 L50'
  AND ic.name = 'HSK63A'

UNION ALL

-- --- Цепочка 12: BT40 ← оправка face mill BT40 D27 ← фреза торцевая D63 ---
SELECT
    sta.global_id,
    ic.id,
    'in',
    true,
    'Машинная сторона: оправка face mill BT40 D27 → BT40 шпиндель'
FROM public.spindle_arbor_catalog sta
CROSS JOIN public.interface_catalog ic
WHERE sta.name = 'Оправка для торцевых фрез BT40 D27 L45'
  AND ic.name = 'BT40'

UNION ALL

-- --- Цепочка 13: HSK63A ← силовой патрон HSK63A D20 ---
SELECT
    sth.global_id,
    ic.id,
    'in',
    true,
    'Машинная сторона: силовой патрон HSK63A D20'
FROM public.spindle_tool_holder_catalog sth
CROSS JOIN public.interface_catalog ic
WHERE sth.name = 'Патрон силовой HSK63A D20'
  AND ic.name = 'HSK63A'

UNION ALL

-- --- Цепочка 14: BT40 ← силовой патрон BT40 D12 Slim ---
SELECT
    sth.global_id,
    ic.id,
    'in',
    true,
    'Машинная сторона: силовой патрон BT40 D12 Slim'
FROM public.spindle_tool_holder_catalog sth
CROSS JOIN public.interface_catalog ic
WHERE sth.name = 'Патрон силовой BT40 D12 Slim'
  AND ic.name = 'BT40'

UNION ALL

-- --- Цепочка 15: Фреза торцевая D40 под оправку shell mill BT40 (инструмент на оправке) ---
SELECT
    mtc.global_id,
    ic.id,
    'in',
    true,
    'Фреза торцевая D40 монтируется на оправку shell mill через BT40'
FROM public.milling_tool_catalog mtc
CROSS JOIN public.interface_catalog ic
WHERE mtc.name = 'Фреза торцевая сборная D40 Z4'
  AND ic.name = 'BT40'

UNION ALL

-- --- Цепочка 16: Фреза концевая D8 Z4 → ER32 ---
SELECT
    mtc.global_id,
    ic.id,
    'in',
    true,
    'Хвостовик D8 входит в цангу ER32'
FROM public.milling_tool_catalog mtc
CROSS JOIN public.interface_catalog ic
WHERE mtc.name = 'Фреза концевая твердосплавная D8 Z4'
  AND ic.name = 'ER32'

UNION ALL

-- --- Цепочка 17: Фреза D4 Z2 → ER16 (малый инструмент) ---
SELECT
    mtc.global_id,
    ic.id,
    'in',
    true,
    'Хвостовик D4 входит в цангу ER16'
FROM public.milling_tool_catalog mtc
CROSS JOIN public.interface_catalog ic
WHERE mtc.name = 'Фреза концевая твердосплавная D4 Z4'
  AND ic.name = 'ER16';
