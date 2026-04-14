CREATE TABLE IF NOT EXISTS public.drilling_tool_catalog (
    -- id: первичный ключ записи (идентификатор модели/типоразмера сверла)
    id BIGSERIAL PRIMARY KEY,
    -- global_id: глобальный идентификатор записи из реестра
    global_id BIGINT NOT NULL,
    -- name: человекочитаемое наименование инструмента
    name TEXT NULL,
    -- cutting_materials: канонический список обрабатываемых материалов через запятую
    cutting_materials TEXT NULL,

    -- child_type_id: идентификатор дочернего logical child-узла, используемого сервером и фронтом
    child_type_id BIGINT NULL,
    -- drill_type: доменный код или алиас типа сверла
    drill_type TEXT NOT NULL,
    -- tool_construction: конструкция сверла
    tool_construction TEXT NOT NULL,
    -- brand_id: производитель/бренд
    brand_id TEXT NULL,
    -- shank_type_id: тип хвостовика/посадки
    --shank_type_id BIGINT NULL,
    -- mounting_type: общий способ крепления/посадки инструмента
    mounting_type TEXT NULL,
    -- coolant_through: признак подачи СОЖ через инструмент
    coolant_through BOOLEAN NULL,

    -- Базовая геометрия и общие технологические поля
    shank_diameter_mm NUMERIC(10, 3) NULL,
    overall_length_mm NUMERIC(10, 3) NULL,
    cutting_diameter_mm NUMERIC(10, 3) NULL,
    flute_length_mm NUMERIC(10, 3) NULL,
    point_angle_deg NUMERIC(10, 3) NULL,
    helix_angle_deg NUMERIC(10, 3) NULL,
    flute_count INTEGER NULL,
    max_drilling_depth_xd NUMERIC(10, 3) NULL,

    -- Специальная геометрия center drills
    pilot_diameter_mm NUMERIC(10, 3) NULL,
    pilot_length_mm NUMERIC(10, 3) NULL,
    countersink_angle_deg NUMERIC(10, 3) NULL,

    -- Специальная геометрия step drills
    min_diameter_mm NUMERIC(10, 3) NULL,
    step_increment_mm NUMERIC(10, 3) NULL,
    step_count INTEGER NULL,

    -- Складской учет и заметки
    qty_on_stock INTEGER NULL,
    qty_in_use INTEGER NULL,
    -- compatible_insert_total_count: количество совместимых не удаленных пластин
    -- (поддерживается триггером из миграции таблицы сопоставлений)
    compatible_insert_total_count BIGINT NULL DEFAULT 0,
    notes TEXT NULL,

    -- image_main: ID изображения (строки) в public.drilling_tool_images, связанного со слотом 'image_main'
    image_main BIGINT NULL,

    -- tool_material: материал инструмента/корпуса
    tool_material TEXT NULL,
    -- rotation_direction: направление вращения/резания
    rotation_direction TEXT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    CONSTRAINT drilling_tool_catalog_qty_on_stock_nonnegative_chk
      CHECK (qty_on_stock IS NULL OR qty_on_stock >= 0),
    CONSTRAINT drilling_tool_catalog_qty_in_use_nonnegative_chk
      CHECK (qty_in_use IS NULL OR qty_in_use >= 0),
    CONSTRAINT drilling_tool_catalog_compatible_insert_total_count_nonnegative_chk
      CHECK (compatible_insert_total_count IS NULL OR compatible_insert_total_count >= 0),
    CONSTRAINT drilling_tool_catalog_flute_count_positive_chk
      CHECK (flute_count IS NULL OR flute_count > 0),
    CONSTRAINT drilling_tool_catalog_step_count_positive_chk
      CHECK (step_count IS NULL OR step_count > 0),
    CONSTRAINT drilling_tool_catalog_shank_diameter_positive_chk
      CHECK (shank_diameter_mm IS NULL OR shank_diameter_mm > 0),
    CONSTRAINT drilling_tool_catalog_overall_length_positive_chk
      CHECK (overall_length_mm IS NULL OR overall_length_mm > 0),
    CONSTRAINT drilling_tool_catalog_cutting_diameter_positive_chk
      CHECK (cutting_diameter_mm IS NULL OR cutting_diameter_mm > 0),
    CONSTRAINT drilling_tool_catalog_flute_length_positive_chk
      CHECK (flute_length_mm IS NULL OR flute_length_mm > 0),
    CONSTRAINT drilling_tool_catalog_point_angle_positive_chk
      CHECK (point_angle_deg IS NULL OR point_angle_deg > 0),
    CONSTRAINT drilling_tool_catalog_helix_angle_positive_chk
      CHECK (helix_angle_deg IS NULL OR helix_angle_deg > 0),
    CONSTRAINT drilling_tool_catalog_max_drilling_depth_xd_positive_chk
      CHECK (max_drilling_depth_xd IS NULL OR max_drilling_depth_xd > 0),
    CONSTRAINT drilling_tool_catalog_pilot_diameter_positive_chk
      CHECK (pilot_diameter_mm IS NULL OR pilot_diameter_mm > 0),
    CONSTRAINT drilling_tool_catalog_pilot_length_positive_chk
      CHECK (pilot_length_mm IS NULL OR pilot_length_mm > 0),
    CONSTRAINT drilling_tool_catalog_countersink_angle_positive_chk
      CHECK (countersink_angle_deg IS NULL OR countersink_angle_deg > 0),
    CONSTRAINT drilling_tool_catalog_min_diameter_positive_chk
      CHECK (min_diameter_mm IS NULL OR min_diameter_mm > 0),
    CONSTRAINT drilling_tool_catalog_step_increment_positive_chk
      CHECK (step_increment_mm IS NULL OR step_increment_mm > 0),
    CONSTRAINT drilling_tool_catalog_global_id_uniq UNIQUE (global_id),
    CONSTRAINT drilling_tool_catalog_global_id_fk
      FOREIGN KEY (global_id)
      REFERENCES public.global_object_registry(global_id),
    CONSTRAINT drilling_tool_catalog_drill_type_chk
      CHECK (
        drill_type IN (
          'twist_drill', 'twist',
          'Спиральные', 'спиральные', 'Спиральное', 'спиральное',
          'spot_drill', 'spotting_drill', 'spot',
          'Засверловочные', 'засверловочные', 'Засверловочное', 'засверловочное',
          'center_drill', 'centre_drill', 'center', 'centre',
          'Центровочные', 'центровочные', 'Центровочное', 'центровочное',
          'step_drill', 'step',
          'Ступенчатые', 'ступенчатые', 'Ступенчатое', 'ступенчатое',
          'gun_drill', 'gundrill', 'gun',
          'Пушечные', 'пушечные', 'Пушечное', 'пушечное',
          'Ружейные', 'ружейные', 'Ружейное', 'ружейное'
        )
      ),
    CONSTRAINT drilling_tool_catalog_tool_construction_chk
      CHECK (tool_construction IN ('solid', 'indexable')),
    CONSTRAINT drilling_tool_catalog_mounting_type_chk
      CHECK (mounting_type IS NULL OR mounting_type IN ('shank', 'arbor', 'shell_mill_arbor', 'modular')),
    CONSTRAINT drilling_tool_catalog_rotation_direction_chk
      CHECK (rotation_direction IS NULL OR rotation_direction IN ('right', 'left', 'neutral'))
);

CREATE INDEX IF NOT EXISTS idx_drilling_tool_catalog_name
    ON public.drilling_tool_catalog (name);

CREATE INDEX IF NOT EXISTS idx_drilling_tool_catalog_cutting_materials
    ON public.drilling_tool_catalog (cutting_materials);

CREATE INDEX IF NOT EXISTS idx_drilling_tool_catalog_name_fts
    ON public.drilling_tool_catalog
    USING GIN (
      (to_tsvector('russian', coalesce(name, '')) ||
       to_tsvector('english', coalesce(name, '')))
    );

CREATE INDEX IF NOT EXISTS idx_drilling_tool_catalog_child_type_id
    ON public.drilling_tool_catalog (child_type_id);

CREATE INDEX IF NOT EXISTS idx_drilling_tool_catalog_brand_id
    ON public.drilling_tool_catalog (brand_id);

CREATE INDEX IF NOT EXISTS idx_drilling_tool_catalog_drill_type
    ON public.drilling_tool_catalog (drill_type);

CREATE INDEX IF NOT EXISTS idx_drilling_tool_catalog_mounting_type
    ON public.drilling_tool_catalog (mounting_type);

CREATE INDEX IF NOT EXISTS idx_drilling_tool_catalog_soft_delete
    ON public.drilling_tool_catalog (is_deleted, deleted_at);

CREATE OR REPLACE FUNCTION public.sync_drilling_tool_catalog_to_registry()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.id IS NULL) THEN
      NEW.id := nextval('public.drilling_tool_catalog_id_seq');
    END IF;

    IF (NEW.global_id IS NULL) THEN
      INSERT INTO public.global_object_registry (object_type, object_id)
      VALUES ('drilling_tool', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    ELSE
      INSERT INTO public.global_object_registry (global_id, object_type, object_id)
      VALUES (NEW.global_id, 'drilling_tool', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    DELETE FROM public.global_object_registry
     WHERE object_type = 'drilling_tool'
       AND object_id = OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_drilling_tool_catalog_to_registry ON public.drilling_tool_catalog;
DROP TRIGGER IF EXISTS trg_sync_drilling_tool_catalog_to_registry_insert ON public.drilling_tool_catalog;
DROP TRIGGER IF EXISTS trg_sync_drilling_tool_catalog_to_registry_delete ON public.drilling_tool_catalog;

CREATE TRIGGER trg_sync_drilling_tool_catalog_to_registry_insert
BEFORE INSERT ON public.drilling_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_drilling_tool_catalog_to_registry();

CREATE TRIGGER trg_sync_drilling_tool_catalog_to_registry_delete
AFTER DELETE ON public.drilling_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_drilling_tool_catalog_to_registry();

CREATE TABLE IF NOT EXISTS public.drilling_tool_images (
    -- id: первичный ключ изображения
    id BIGSERIAL PRIMARY KEY,

    -- tool_id: ссылка на инструмент (1 инструмент -> N изображений по слотам)
    tool_id BIGINT NOT NULL REFERENCES public.drilling_tool_catalog(id) ON DELETE RESTRICT,

    -- slot: имя колонки в drilling_tool_catalog, к которой относится изображение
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

    CONSTRAINT drilling_tool_images_slot_allowed_chk
      CHECK (slot IN ('image_main'))
);

CREATE UNIQUE INDEX IF NOT EXISTS ux_drilling_tool_images_tool_slot_active
    ON public.drilling_tool_images (tool_id, slot)
    WHERE is_deleted = false;

ALTER TABLE public.drilling_tool_catalog
  DROP CONSTRAINT IF EXISTS drilling_tool_catalog_image_main_fk;

ALTER TABLE public.drilling_tool_catalog
  ADD CONSTRAINT drilling_tool_catalog_image_main_fk
  FOREIGN KEY (image_main)
  REFERENCES public.drilling_tool_images(id)
  ON DELETE SET NULL;

CREATE INDEX IF NOT EXISTS idx_drilling_tool_images_tool_id
    ON public.drilling_tool_images (tool_id);

CREATE INDEX IF NOT EXISTS idx_drilling_tool_images_tool_id_slot
    ON public.drilling_tool_images (tool_id, slot);

CREATE INDEX IF NOT EXISTS idx_drilling_tool_images_soft_delete
    ON public.drilling_tool_images (is_deleted, deleted_at);

CREATE OR REPLACE FUNCTION public.sync_drilling_tool_images_to_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.is_deleted = false) THEN
      EXECUTE format('UPDATE public.drilling_tool_catalog SET %I = $1 WHERE id = $2', NEW.slot)
        USING NEW.id, NEW.tool_id;
    END IF;
    RETURN NEW;
  END IF;

  IF (TG_OP = 'UPDATE') THEN
    IF (NEW.tool_id <> OLD.tool_id) OR (NEW.slot <> OLD.slot) OR (NEW.is_deleted <> OLD.is_deleted) THEN
      EXECUTE format('UPDATE public.drilling_tool_catalog SET %I = NULL WHERE id = $1 AND %I = $2', OLD.slot, OLD.slot)
        USING OLD.tool_id, OLD.id;
    END IF;

    IF (NEW.is_deleted = false) THEN
      EXECUTE format('UPDATE public.drilling_tool_catalog SET %I = $1 WHERE id = $2', NEW.slot)
        USING NEW.id, NEW.tool_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    EXECUTE format('UPDATE public.drilling_tool_catalog SET %I = NULL WHERE id = $1 AND %I = $2', OLD.slot, OLD.slot)
      USING OLD.tool_id, OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_drilling_tool_images_to_catalog ON public.drilling_tool_images;

CREATE TRIGGER trg_sync_drilling_tool_images_to_catalog
AFTER INSERT OR UPDATE OR DELETE ON public.drilling_tool_images
FOR EACH ROW
EXECUTE FUNCTION public.sync_drilling_tool_images_to_catalog();

CREATE OR REPLACE FUNCTION public.prevent_restore_when_parent_deleted_drilling_tool_images()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF NEW.is_deleted = false AND (OLD.is_deleted = true OR OLD.deleted_at IS NOT NULL) THEN
    IF EXISTS (
      SELECT 1 FROM public.drilling_tool_catalog t
      WHERE t.id = NEW.tool_id AND t.is_deleted = true
    ) THEN
      RAISE EXCEPTION 'Cannot restore drilling_tool_images: parent drilling_tool_catalog(id=%) is soft-deleted. Restore parent first.', NEW.tool_id;
    END IF;
  END IF;
  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_prevent_restore_drilling_tool_images ON public.drilling_tool_images;

CREATE TRIGGER trg_prevent_restore_drilling_tool_images
BEFORE UPDATE OF is_deleted, deleted_at ON public.drilling_tool_images
FOR EACH ROW
EXECUTE FUNCTION public.prevent_restore_when_parent_deleted_drilling_tool_images();

CREATE OR REPLACE FUNCTION public.cascade_soft_delete_from_drilling_tool_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (NEW.is_deleted IS NOT DISTINCT FROM OLD.is_deleted)
     AND (NEW.deleted_at IS NOT DISTINCT FROM OLD.deleted_at) THEN
    RETURN NEW;
  END IF;

  IF NEW.is_deleted = true THEN
    UPDATE public.drilling_tool_images i
       SET is_deleted = true,
           deleted_at = now()
     WHERE i.tool_id = NEW.id
       AND (i.is_deleted IS DISTINCT FROM true OR i.deleted_at IS NULL);
  ELSE
    UPDATE public.drilling_tool_images i
       SET is_deleted = false,
           deleted_at = NULL
     WHERE i.tool_id = NEW.id
       AND (i.is_deleted IS DISTINCT FROM false OR i.deleted_at IS NOT NULL);
  END IF;

  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_cascade_soft_delete_from_drilling_tool_catalog ON public.drilling_tool_catalog;

CREATE TRIGGER trg_cascade_soft_delete_from_drilling_tool_catalog
AFTER UPDATE OF is_deleted, deleted_at ON public.drilling_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.cascade_soft_delete_from_drilling_tool_catalog();

DROP TRIGGER IF EXISTS trg_refresh_oib_owner_from_dtool
  ON public.drilling_tool_catalog;

CREATE TRIGGER trg_refresh_oib_owner_from_dtool
AFTER UPDATE OF name ON public.drilling_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.refresh_oib_owner_fields_from_catalog('drilling_tool');

DROP TRIGGER IF EXISTS trg_cascade_oib_from_dtool
  ON public.drilling_tool_catalog;

CREATE TRIGGER trg_cascade_oib_from_dtool
AFTER UPDATE OF is_deleted, deleted_at ON public.drilling_tool_catalog
FOR EACH ROW
EXECUTE FUNCTION public.cascade_soft_delete_from_owner_to_oib();
