CREATE TABLE IF NOT EXISTS public.milling_tool_catalog (
    -- id: первичный ключ записи (идентификатор модели/типоразмера фрезы)
    id BIGSERIAL PRIMARY KEY,
    -- global_id: глобальный идентификатор записи из реестра
    global_id BIGINT NOT NULL,
    -- name: человекочитаемое наименование инструмента (например: "Фреза концевая сферическая D12 R6")
    name TEXT NULL,
    -- cutting_materials: канонический список обрабатываемых материалов через запятую
    -- (например: "carbon_steel,stainless_steel,aluminum")
    cutting_materials TEXT NULL,

    -- reference ids: ссылки на локальные справочники (FOREIGN KEY можно добавить позже)
    -- child_type_id: идентификатор дочернего узла/подтипа, используемого сервером и фронтом
    -- Должен быть согласован по смыслу с cutter_type.
    child_type_id BIGINT NULL,
    -- cutter_type: базовый тип фрезы как доменный текстовый код
    -- (например: end_mill, ball_end_mill, corner_radius_end_mill, face_mill, slot_mill, chamfer_mill, taper_mill)
    cutter_type TEXT NOT NULL,
    -- tool_construction: конструкция фрезы
    -- (например: solid, indexable)
    tool_construction TEXT NOT NULL,
    -- brand_id: производитель/бренд
    brand_id TEXT NULL,
    -- shank_type_id: тип хвостовика для инструмента с хвостовиком
    -- (например: цилиндрический, Weldon, конус и т.п.)
    -- shank_type_id BIGINT NULL,
    -- mounting_type: общий способ крепления/посадки инструмента
    -- Используется как более широкая классификация, чем shank_type_id.
    -- (например: shank, arbor, shell_mill_arbor, modular)
    mounting_type TEXT NULL,

    -- coolant_through: признак подачи СОЖ через инструмент (true/false)
    coolant_through BOOLEAN NULL,

    -- shank_diameter_mm: диаметр хвостовика, мм
    shank_diameter_mm NUMERIC(10, 3) NULL,
    -- overall_length_mm: общая длина инструмента, мм
    overall_length_mm NUMERIC(10, 3) NULL,
    -- cutting_diameter_mm: режущий диаметр (D), мм
    cutting_diameter_mm NUMERIC(10, 3) NULL,
    -- flute_length_mm: длина режущей части (длина канавок), мм
    flute_length_mm NUMERIC(10, 3) NULL,
    -- corner_radius_mm: радиус на углу (R), мм; 0 = острый угол
    corner_radius_mm NUMERIC(10, 3) NULL DEFAULT 0,
    -- taper_angle_deg: угол конусности, градусы (для конических фрез)
    taper_angle_deg NUMERIC(10, 3) NULL,
    -- teeth_count: общее количество режущих зубьев/позиций (Z)
    -- Используется и для монолитных, и для сборных фрез.
    teeth_count INTEGER NULL,
    -- max_ramp_angle_deg: максимально допустимый угол наклонного врезания в материал, градусы
    max_ramp_angle_deg NUMERIC(10, 3) NULL,

    -- helix_angle_deg: угол спирали, градусы
    helix_angle_deg NUMERIC(10, 3) NULL,

    -- qty_on_stock: количество на складе (остаток), шт.
    qty_on_stock INTEGER NULL,

    -- qty_in_use: количество в пользовании/в работе, шт.
    qty_in_use INTEGER NULL,

    -- compatible_insert_total_count: количество совместимых не удаленных пластин
    -- (поддерживается триггером из миграции таблицы сопоставлений)
    compatible_insert_total_count BIGINT NULL DEFAULT 0,

    -- notes: комментарий/примечания
    notes TEXT NULL,

    -- image_exists: ID изображения (строки) в public.milling_tool_images, связанного со слотом 'image_exists'
    -- NULL = изображения нет
    image_exists BIGINT NULL,

    -- tool_material: материал инструмента/корпуса в свободной текстовой форме
    -- (например: carbide, hss, steel_body)
    tool_material TEXT NULL,

    -- rotation_direction: направление вращения/резания
    -- (например: right, left, neutral)
    rotation_direction TEXT NULL,


    -- is_deleted: признак soft delete (true = скрыта)
    is_deleted BOOLEAN NOT NULL DEFAULT false,

    -- deleted_at: время soft delete (NULL = не удалена)
    deleted_at TIMESTAMPTZ NULL,

    -- constraints: количества не могут быть отрицательными (NULL допустим для MVP)
    CONSTRAINT milling_tool_catalog_qty_on_stock_nonnegative_chk
      CHECK (qty_on_stock IS NULL OR qty_on_stock >= 0),
    CONSTRAINT milling_tool_catalog_qty_in_use_nonnegative_chk
      CHECK (qty_in_use IS NULL OR qty_in_use >= 0),
    CONSTRAINT milling_tool_catalog_compatible_insert_total_count_nonnegative_chk
      CHECK (compatible_insert_total_count IS NULL OR compatible_insert_total_count >= 0),
    CONSTRAINT milling_tool_catalog_global_id_uniq UNIQUE (global_id),
    CONSTRAINT milling_tool_catalog_global_id_fk
      FOREIGN KEY (global_id)
      REFERENCES public.global_object_registry(global_id)
);

-- indexes: ускоряют поиск/фильтрацию (ценой небольшого замедления вставки/обновления)
CREATE INDEX IF NOT EXISTS idx_milling_tool_catalog_name
    ON public.milling_tool_catalog (name);

CREATE INDEX IF NOT EXISTS idx_milling_tool_catalog_cutting_materials
    ON public.milling_tool_catalog (cutting_materials);

-- FTS по name: двуязычная токенизация для русских и английских терминов
CREATE INDEX IF NOT EXISTS idx_milling_tool_catalog_name_fts
    ON public.milling_tool_catalog
    USING GIN (
      (to_tsvector('russian', coalesce(name, '')) ||
       to_tsvector('english', coalesce(name, '')))
    );

CREATE INDEX IF NOT EXISTS idx_milling_tool_catalog_child_type_id
    ON public.milling_tool_catalog (child_type_id);

CREATE INDEX IF NOT EXISTS idx_milling_tool_catalog_brand_id
    ON public.milling_tool_catalog (brand_id);

CREATE INDEX IF NOT EXISTS idx_milling_tool_catalog_soft_delete
    ON public.milling_tool_catalog (is_deleted, deleted_at);

-- Проверка использования индексов (выполнять вручную при валидации миграции):
-- EXPLAIN SELECT * FROM public.milling_tool_catalog WHERE name = 'Фреза концевая D12';
-- EXPLAIN SELECT * FROM public.milling_tool_catalog WHERE cutting_materials = 'сталь, алюминий';
-- EXPLAIN SELECT * FROM public.milling_tool_catalog
--   WHERE (to_tsvector('russian', coalesce(name, '')) || to_tsvector('english', coalesce(name, '')))
--         @@ plainto_tsquery('russian', 'фреза');
-- EXPLAIN SELECT * FROM public.milling_tool_catalog
--   WHERE (to_tsvector('russian', coalesce(name, '')) || to_tsvector('english', coalesce(name, '')))
--         @@ plainto_tsquery('english', 'endmill');

-- Sync-триггеры: автоматическая синхронизация с global_object_registry
CREATE OR REPLACE FUNCTION public.sync_milling_tool_catalog_to_registry()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    -- если id не задан вручную, выделяем из последовательности
    IF (NEW.id IS NULL) THEN
      NEW.id := nextval('public.milling_tool_catalog_id_seq');
    END IF;

    IF (NEW.global_id IS NULL) THEN
      INSERT INTO public.global_object_registry (object_type, object_id)
      VALUES ('milling_tool', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    ELSE
      INSERT INTO public.global_object_registry (global_id, object_type, object_id)
      VALUES (NEW.global_id, 'milling_tool', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    DELETE FROM public.global_object_registry
     WHERE object_type = 'milling_tool'
       AND object_id = OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_milling_tool_catalog_to_registry ON public.milling_tool_catalog;
DROP TRIGGER IF EXISTS trg_sync_milling_tool_catalog_to_registry_insert ON public.milling_tool_catalog;
DROP TRIGGER IF EXISTS trg_sync_milling_tool_catalog_to_registry_delete ON public.milling_tool_catalog;

-- Триггеры: BEFORE INSERT и AFTER DELETE (два триггера для обхода FK при удалении из registry).
CREATE TRIGGER trg_sync_milling_tool_catalog_to_registry_insert
BEFORE INSERT ON public.milling_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_milling_tool_catalog_to_registry();

CREATE TRIGGER trg_sync_milling_tool_catalog_to_registry_delete
AFTER DELETE ON public.milling_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_milling_tool_catalog_to_registry();

-- Таблица изображений для инструментов (1:N связь с milling_tool_catalog)
-- Хранит ссылки на MinIO для большого и маленького изображений
-- 1:N связь: один инструмент -> много изображений (по слотам image_*)
CREATE TABLE IF NOT EXISTS public.milling_tool_images (
    -- id: первичный ключ изображения
    id BIGSERIAL PRIMARY KEY,

    -- tool_id: ссылка на инструмент (1 инструмент -> N изображений)
    -- hard delete родителя блокируется, пока есть дети
    tool_id BIGINT NOT NULL REFERENCES public.milling_tool_catalog(id) ON DELETE RESTRICT,

    -- slot: имя колонки в milling_tool_catalog, к которой относится изображение (например: 'image_exists')
    slot TEXT NOT NULL,

    -- big: большое изображение (оригинал)
    big_bucket TEXT NULL,
    big_object_key TEXT NULL,
    big_mime_type TEXT NULL,
    big_size_bytes BIGINT NULL,

    -- small: маленькое изображение (превью, копия большого)
    small_bucket TEXT NULL,
    small_object_key TEXT NULL,
    small_mime_type TEXT NULL,
    small_size_bytes BIGINT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT milling_tool_images_slot_allowed_chk
      CHECK (slot IN ('image_exists'))
);

-- одно активное изображение на slot для конкретного инструмента
CREATE UNIQUE INDEX IF NOT EXISTS ux_milling_tool_images_tool_slot_active
    ON public.milling_tool_images (tool_id, slot)
    WHERE is_deleted = false;

-- FK: image_exists -> milling_tool_images.id
ALTER TABLE public.milling_tool_catalog
  DROP CONSTRAINT IF EXISTS milling_tool_catalog_image_exists_fk;

ALTER TABLE public.milling_tool_catalog
  ADD CONSTRAINT milling_tool_catalog_image_exists_fk
  FOREIGN KEY (image_exists)
  REFERENCES public.milling_tool_images(id)
  ON DELETE SET NULL;

-- Индексы для частых выборок
CREATE INDEX IF NOT EXISTS idx_milling_tool_images_tool_id
    ON public.milling_tool_images (tool_id);

CREATE INDEX IF NOT EXISTS idx_milling_tool_images_tool_id_slot
    ON public.milling_tool_images (tool_id, slot);

CREATE INDEX IF NOT EXISTS idx_milling_tool_images_soft_delete
    ON public.milling_tool_images (is_deleted, deleted_at);

-- Sync-триггер: изменения в milling_tool_images синхронизируют соответствующую image_* колонку в milling_tool_catalog
CREATE OR REPLACE FUNCTION public.sync_milling_tool_images_to_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.is_deleted = false) THEN
      EXECUTE format('UPDATE public.milling_tool_catalog SET %I = $1 WHERE id = $2', NEW.slot)
        USING NEW.id, NEW.tool_id;
    END IF;
    RETURN NEW;
  END IF;

  IF (TG_OP = 'UPDATE') THEN
    -- если картинку переместили/переименовали/поменяли soft-статус,
    -- сначала очистим старую ячейку (только если она указывала на OLD.id)
    IF (NEW.tool_id <> OLD.tool_id) OR (NEW.slot <> OLD.slot) OR (NEW.is_deleted <> OLD.is_deleted) THEN
      EXECUTE format('UPDATE public.milling_tool_catalog SET %I = NULL WHERE id = $1 AND %I = $2', OLD.slot, OLD.slot)
        USING OLD.tool_id, OLD.id;
    END IF;

    IF (NEW.is_deleted = false) THEN
      -- затем выставим новую ячейку
      EXECUTE format('UPDATE public.milling_tool_catalog SET %I = $1 WHERE id = $2', NEW.slot)
        USING NEW.id, NEW.tool_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    EXECUTE format('UPDATE public.milling_tool_catalog SET %I = NULL WHERE id = $1 AND %I = $2', OLD.slot, OLD.slot)
      USING OLD.tool_id, OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_milling_tool_images_to_catalog ON public.milling_tool_images;

CREATE TRIGGER trg_sync_milling_tool_images_to_catalog
AFTER INSERT OR UPDATE OR DELETE ON public.milling_tool_images
FOR EACH ROW
EXECUTE FUNCTION public.sync_milling_tool_images_to_catalog();

-- Trigger function: prevent_restore_when_parent_deleted_milling_tool_images
-- Что делает:
-- - BEFORE UPDATE OF is_deleted, deleted_at на milling_tool_images
--   запрещает restore (is_deleted=false), если родитель milling_tool_catalog помечен is_deleted=true.
CREATE OR REPLACE FUNCTION public.prevent_restore_when_parent_deleted_milling_tool_images()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF NEW.is_deleted = false AND (OLD.is_deleted = true OR OLD.deleted_at IS NOT NULL) THEN
    IF EXISTS (
      SELECT 1 FROM public.milling_tool_catalog t
      WHERE t.id = NEW.tool_id AND t.is_deleted = true
    ) THEN
      RAISE EXCEPTION 'Cannot restore milling_tool_images: parent milling_tool_catalog(id=%) is soft-deleted. Restore parent first.', NEW.tool_id;
    END IF;
  END IF;
  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_prevent_restore_when_parent_deleted_milling_tool_images ON public.milling_tool_images;

CREATE TRIGGER trg_prevent_restore_when_parent_deleted_milling_tool_images
BEFORE UPDATE OF is_deleted, deleted_at ON public.milling_tool_images
FOR EACH ROW
EXECUTE FUNCTION public.prevent_restore_when_parent_deleted_milling_tool_images();

-- Trigger function: cascade_soft_delete_from_milling_tool_catalog
-- Что делает:
-- - AFTER UPDATE OF is_deleted, deleted_at на milling_tool_catalog
--   каскадирует soft-delete/restore в milling_tool_images.
-- - При soft-delete детям ставит is_deleted=true, deleted_at=now().
-- - При restore детям ставит is_deleted=false, deleted_at=NULL.
CREATE OR REPLACE FUNCTION public.cascade_soft_delete_from_milling_tool_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (NEW.is_deleted IS NOT DISTINCT FROM OLD.is_deleted)
     AND (NEW.deleted_at IS NOT DISTINCT FROM OLD.deleted_at) THEN
    RETURN NEW;
  END IF;

  IF NEW.is_deleted = true THEN
    UPDATE public.milling_tool_images i
       SET is_deleted = true,
           deleted_at = now()
     WHERE i.tool_id = NEW.id
       AND (i.is_deleted IS DISTINCT FROM true OR i.deleted_at IS NULL);
  ELSE
    UPDATE public.milling_tool_images i
       SET is_deleted = false,
           deleted_at = NULL
     WHERE i.tool_id = NEW.id
       AND (i.is_deleted IS DISTINCT FROM false OR i.deleted_at IS NOT NULL);
  END IF;

  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_cascade_soft_delete_from_milling_tool_catalog ON public.milling_tool_catalog;

CREATE TRIGGER trg_cascade_soft_delete_from_milling_tool_catalog
AFTER UPDATE OF is_deleted, deleted_at ON public.milling_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.cascade_soft_delete_from_milling_tool_catalog();

-- Trigger function: refresh_oib_owner_fields_from_catalog
-- Что делает:
-- - AFTER UPDATE OF name на owner catalog-таблицах
--   синхронизирует owner_object_type/owner_name в object_interface_binding.
CREATE OR REPLACE FUNCTION public.refresh_oib_owner_fields_from_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
DECLARE
  v_object_type TEXT;
BEGIN
  IF to_regclass('public.object_interface_binding') IS NULL THEN
    RETURN NEW;
  END IF;

  IF TG_NARGS < 1 OR TG_ARGV[0] IS NULL OR TG_ARGV[0] = '' THEN
    RAISE EXCEPTION 'refresh_oib_owner_fields_from_catalog requires owner object_type argument';
  END IF;

  IF NEW.global_id IS NULL OR NEW.name IS NOT DISTINCT FROM OLD.name THEN
    RETURN NEW;
  END IF;

  v_object_type := TG_ARGV[0];

  UPDATE public.object_interface_binding b
     SET owner_object_type = v_object_type,
         owner_name = NEW.name
   WHERE b.owner_global_id = NEW.global_id
     AND (
       b.owner_object_type IS DISTINCT FROM v_object_type OR
       b.owner_name IS DISTINCT FROM NEW.name
     );

  RETURN NEW;
END;
$$;

-- Trigger function: cascade_soft_delete_from_owner_to_oib
-- Что делает:
-- - AFTER UPDATE OF is_deleted, deleted_at на owner catalog-таблицах
--   каскадирует soft-delete/restore в object_interface_binding по owner_global_id.
CREATE OR REPLACE FUNCTION public.cascade_soft_delete_from_owner_to_oib()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF to_regclass('public.object_interface_binding') IS NULL THEN
    RETURN NEW;
  END IF;

  IF NEW.global_id IS NULL THEN
    RETURN NEW;
  END IF;

  IF (NEW.is_deleted IS NOT DISTINCT FROM OLD.is_deleted)
     AND (NEW.deleted_at IS NOT DISTINCT FROM OLD.deleted_at) THEN
    RETURN NEW;
  END IF;

  IF NEW.is_deleted = true THEN
    UPDATE public.object_interface_binding b
       SET is_deleted = true,
           deleted_at = now()
     WHERE b.owner_global_id = NEW.global_id
       AND (b.is_deleted IS DISTINCT FROM true OR b.deleted_at IS NULL);
  ELSE
    UPDATE public.object_interface_binding b
       SET is_deleted = false,
           deleted_at = NULL
     WHERE b.owner_global_id = NEW.global_id
       AND EXISTS (
         SELECT 1
           FROM public.interface_catalog i
          WHERE i.id = b.interface_id
            AND i.is_deleted = false
       )
       AND (b.is_deleted IS DISTINCT FROM false OR b.deleted_at IS NOT NULL);
  END IF;

  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_refresh_oib_owner_from_mtool
  ON public.milling_tool_catalog;

CREATE TRIGGER trg_refresh_oib_owner_from_mtool
AFTER UPDATE OF name ON public.milling_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.refresh_oib_owner_fields_from_catalog('milling_tool');

DROP TRIGGER IF EXISTS trg_cascade_oib_from_mtool
  ON public.milling_tool_catalog;

CREATE TRIGGER trg_cascade_oib_from_mtool
AFTER UPDATE OF is_deleted, deleted_at ON public.milling_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.cascade_soft_delete_from_owner_to_oib();
