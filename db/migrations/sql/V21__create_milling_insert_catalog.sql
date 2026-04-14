CREATE TABLE IF NOT EXISTS public.milling_insert_catalog (
    -- id: первичный ключ записи (идентификатор модели/типоразмера пластины)
    id BIGSERIAL PRIMARY KEY,
    -- global_id: глобальный идентификатор записи из реестра
    global_id BIGINT NOT NULL,
    -- name: человекочитаемое наименование инструмента
    name TEXT NULL,
    -- cutting_materials: канонический список обрабатываемых материалов через запятую
    cutting_materials TEXT NULL,

    -- child_type_id: идентификатор дочернего logical child-узла, используемого сервером и фронтом
    child_type_id BIGINT NULL,
    -- insert_type: доменный код или алиас типа фрезерной пластины
    insert_type TEXT NOT NULL,
    -- iso_code: полный ISO-код пластины в текстовом виде
    iso_code TEXT NULL,
    -- manufacturer_code: артикул/код производителя
    manufacturer_code TEXT NULL,
    -- brand_id: производитель/бренд
    --brand_id BIGINT NULL,
    -- brand_id: производитель/бренд
    brand_id TEXT NULL,

    -- Классификация и эксплуатационные признаки
    application_group TEXT NULL,
    chipbreaker_code TEXT NULL,
    coating TEXT NULL,

    -- Разложение ISO-кода по отдельным компонентам
    shape_code TEXT NULL,
    relief_angle_code TEXT NULL,
    tolerance_code TEXT NULL,
    size_code TEXT NULL,
    thickness_code TEXT NULL,
    nose_radius_code TEXT NULL,

    -- Числовая геометрия
    inscribed_circle_mm NUMERIC(10, 3) NULL,
    insert_thickness_mm NUMERIC(10, 3) NULL,
    cutting_edge_length_mm NUMERIC(10, 3) NULL,
    nose_radius_mm NUMERIC(10, 3) NULL,
    cutting_width_mm NUMERIC(10, 3) NULL,
    max_cut_depth_mm NUMERIC(10, 3) NULL,

    -- Складской учет и заметки
    qty_on_stock INTEGER NULL,
    qty_in_use INTEGER NULL,
    -- compatible_tool_total_count: количество совместимых не удаленных инструментов
    -- (поддерживается триггером из миграции таблицы сопоставлений)
    compatible_tool_total_count BIGINT NULL DEFAULT 0,
    notes TEXT NULL,

    -- image_main: ID изображения (строки) в public.milling_insert_images, связанного со слотом 'image_main'
    image_main BIGINT NULL,

    -- tool_material: материал основы пластины в свободной текстовой форме
    tool_material TEXT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    CONSTRAINT milling_insert_catalog_qty_on_stock_nonnegative_chk
      CHECK (qty_on_stock IS NULL OR qty_on_stock >= 0),
    CONSTRAINT milling_insert_catalog_qty_in_use_nonnegative_chk
      CHECK (qty_in_use IS NULL OR qty_in_use >= 0),
    CONSTRAINT milling_insert_catalog_compatible_tool_total_count_nonnegative_chk
      CHECK (compatible_tool_total_count IS NULL OR compatible_tool_total_count >= 0),
    CONSTRAINT milling_insert_catalog_inscribed_circle_positive_chk
      CHECK (inscribed_circle_mm IS NULL OR inscribed_circle_mm > 0),
    CONSTRAINT milling_insert_catalog_insert_thickness_positive_chk
      CHECK (insert_thickness_mm IS NULL OR insert_thickness_mm > 0),
    CONSTRAINT milling_insert_catalog_cutting_edge_length_positive_chk
      CHECK (cutting_edge_length_mm IS NULL OR cutting_edge_length_mm > 0),
    CONSTRAINT milling_insert_catalog_nose_radius_nonnegative_chk
      CHECK (nose_radius_mm IS NULL OR nose_radius_mm >= 0),
    CONSTRAINT milling_insert_catalog_cutting_width_positive_chk
      CHECK (cutting_width_mm IS NULL OR cutting_width_mm > 0),
    CONSTRAINT milling_insert_catalog_max_cut_depth_positive_chk
      CHECK (max_cut_depth_mm IS NULL OR max_cut_depth_mm > 0),
    CONSTRAINT milling_insert_catalog_global_id_uniq UNIQUE (global_id),
    CONSTRAINT milling_insert_catalog_global_id_fk
      FOREIGN KEY (global_id)
      REFERENCES public.global_object_registry(global_id),
    CONSTRAINT milling_insert_catalog_insert_type_chk
      CHECK (
        insert_type IN (
          'milling_insert', 'milling',
          'Milling Inserts', 'milling inserts',
          'Milling Insert', 'milling insert',
          'Фрезерные пластины', 'фрезерные пластины',
          'Фрезерная пластина', 'фрезерная пластина',
          'face_milling_insert', 'face_milling', 'face',
          'Face Milling Inserts', 'face milling inserts',
          'Face Milling Insert', 'face milling insert',
          'Торцевые', 'торцевые', 'Торцевая', 'торцевая',
          'shoulder_milling_insert', 'shoulder_milling', 'shoulder', 'contour',
          'Shoulder Milling Inserts', 'shoulder milling inserts',
          'Shoulder Milling Insert', 'shoulder milling insert',
          'Контурные', 'контурные', 'Контурная', 'контурная',
          'high_feed_insert', 'high_feed', 'highfeed',
          'High Feed Inserts', 'high feed inserts',
          'High Feed Insert', 'high feed insert',
          'Высокоподача', 'высокоподача',
          'chamfer_milling_insert', 'chamfer_milling', 'chamfer',
          'Chamfer Milling Inserts', 'chamfer milling inserts',
          'Chamfer Milling Insert', 'chamfer milling insert',
          'Фасочные', 'фасочные', 'Фасочная', 'фасочная'
        )
      ),
    CONSTRAINT milling_insert_catalog_application_group_chk
      CHECK (
        application_group IS NULL OR application_group IN (
          'P', 'M', 'K', 'N', 'S', 'H',
          'p', 'm', 'k', 'n', 's', 'h'
        )
      )
);

CREATE INDEX IF NOT EXISTS idx_milling_insert_catalog_name
    ON public.milling_insert_catalog (name);

CREATE INDEX IF NOT EXISTS idx_milling_insert_catalog_cutting_materials
    ON public.milling_insert_catalog (cutting_materials);

CREATE INDEX IF NOT EXISTS idx_milling_insert_catalog_name_fts
    ON public.milling_insert_catalog
    USING GIN (
      (to_tsvector('russian', coalesce(name, '')) ||
       to_tsvector('english', coalesce(name, '')))
    );

CREATE INDEX IF NOT EXISTS idx_milling_insert_catalog_child_type_id
    ON public.milling_insert_catalog (child_type_id);

CREATE INDEX IF NOT EXISTS idx_milling_insert_catalog_brand_id
    ON public.milling_insert_catalog (brand_id);

CREATE INDEX IF NOT EXISTS idx_milling_insert_catalog_insert_type
    ON public.milling_insert_catalog (insert_type);

CREATE INDEX IF NOT EXISTS idx_milling_insert_catalog_manufacturer_code
    ON public.milling_insert_catalog (manufacturer_code);

CREATE INDEX IF NOT EXISTS idx_milling_insert_catalog_iso_code
    ON public.milling_insert_catalog (iso_code);

CREATE INDEX IF NOT EXISTS idx_milling_insert_catalog_application_group
    ON public.milling_insert_catalog (application_group);

CREATE INDEX IF NOT EXISTS idx_milling_insert_catalog_soft_delete
    ON public.milling_insert_catalog (is_deleted, deleted_at);

CREATE OR REPLACE FUNCTION public.sync_milling_insert_catalog_to_registry()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.id IS NULL) THEN
      NEW.id := nextval('public.milling_insert_catalog_id_seq');
    END IF;

    IF (NEW.global_id IS NULL) THEN
      INSERT INTO public.global_object_registry (object_type, object_id)
      VALUES ('milling_insert', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    ELSE
      INSERT INTO public.global_object_registry (global_id, object_type, object_id)
      VALUES (NEW.global_id, 'milling_insert', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    DELETE FROM public.global_object_registry
     WHERE object_type = 'milling_insert'
       AND object_id = OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_milling_insert_catalog_to_registry ON public.milling_insert_catalog;
DROP TRIGGER IF EXISTS trg_sync_milling_insert_catalog_to_registry_insert ON public.milling_insert_catalog;
DROP TRIGGER IF EXISTS trg_sync_milling_insert_catalog_to_registry_delete ON public.milling_insert_catalog;

CREATE TRIGGER trg_sync_milling_insert_catalog_to_registry_insert
BEFORE INSERT ON public.milling_insert_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_milling_insert_catalog_to_registry();

CREATE TRIGGER trg_sync_milling_insert_catalog_to_registry_delete
AFTER DELETE ON public.milling_insert_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_milling_insert_catalog_to_registry();

CREATE TABLE IF NOT EXISTS public.milling_insert_images (
    id BIGSERIAL PRIMARY KEY,

    -- tool_id: ссылка на запись из milling_insert_catalog
    tool_id BIGINT NOT NULL REFERENCES public.milling_insert_catalog(id) ON DELETE RESTRICT,
    slot TEXT NOT NULL,

    big_bucket TEXT NULL,
    big_object_key TEXT NULL,
    big_mime_type TEXT NULL,
    big_size_bytes BIGINT NULL,

    small_bucket TEXT NULL,
    small_object_key TEXT NULL,
    small_mime_type TEXT NULL,
    small_size_bytes BIGINT NULL,

    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT milling_insert_images_slot_allowed_chk
      CHECK (slot IN ('image_main'))
);

CREATE UNIQUE INDEX IF NOT EXISTS ux_milling_insert_images_tool_slot_active
    ON public.milling_insert_images (tool_id, slot)
    WHERE is_deleted = false;

ALTER TABLE public.milling_insert_catalog
  DROP CONSTRAINT IF EXISTS milling_insert_catalog_image_main_fk;

ALTER TABLE public.milling_insert_catalog
  ADD CONSTRAINT milling_insert_catalog_image_main_fk
  FOREIGN KEY (image_main)
  REFERENCES public.milling_insert_images(id)
  ON DELETE SET NULL;

CREATE INDEX IF NOT EXISTS idx_milling_insert_images_tool_id
    ON public.milling_insert_images (tool_id);

CREATE INDEX IF NOT EXISTS idx_milling_insert_images_tool_id_slot
    ON public.milling_insert_images (tool_id, slot);

CREATE INDEX IF NOT EXISTS idx_milling_insert_images_soft_delete
    ON public.milling_insert_images (is_deleted, deleted_at);

CREATE OR REPLACE FUNCTION public.sync_milling_insert_images_to_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.is_deleted = false) THEN
      EXECUTE format('UPDATE public.milling_insert_catalog SET %I = $1 WHERE id = $2', NEW.slot)
        USING NEW.id, NEW.tool_id;
    END IF;
    RETURN NEW;
  END IF;

  IF (TG_OP = 'UPDATE') THEN
    IF (NEW.tool_id <> OLD.tool_id) OR (NEW.slot <> OLD.slot) OR (NEW.is_deleted <> OLD.is_deleted) THEN
      EXECUTE format('UPDATE public.milling_insert_catalog SET %I = NULL WHERE id = $1 AND %I = $2', OLD.slot, OLD.slot)
        USING OLD.tool_id, OLD.id;
    END IF;

    IF (NEW.is_deleted = false) THEN
      EXECUTE format('UPDATE public.milling_insert_catalog SET %I = $1 WHERE id = $2', NEW.slot)
        USING NEW.id, NEW.tool_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    EXECUTE format('UPDATE public.milling_insert_catalog SET %I = NULL WHERE id = $1 AND %I = $2', OLD.slot, OLD.slot)
      USING OLD.tool_id, OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_milling_insert_images_to_catalog ON public.milling_insert_images;

CREATE TRIGGER trg_sync_milling_insert_images_to_catalog
AFTER INSERT OR UPDATE OR DELETE ON public.milling_insert_images
FOR EACH ROW
EXECUTE FUNCTION public.sync_milling_insert_images_to_catalog();

CREATE OR REPLACE FUNCTION public.prevent_restore_when_parent_deleted_milling_insert_images()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF NEW.is_deleted = false AND (OLD.is_deleted = true OR OLD.deleted_at IS NOT NULL) THEN
    IF EXISTS (
      SELECT 1 FROM public.milling_insert_catalog t
      WHERE t.id = NEW.tool_id AND t.is_deleted = true
    ) THEN
      RAISE EXCEPTION 'Cannot restore milling_insert_images: parent milling_insert_catalog(id=%) is soft-deleted. Restore parent first.', NEW.tool_id;
    END IF;
  END IF;
  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_prevent_restore_milling_insert_images ON public.milling_insert_images;

CREATE TRIGGER trg_prevent_restore_milling_insert_images
BEFORE UPDATE OF is_deleted, deleted_at ON public.milling_insert_images
FOR EACH ROW
EXECUTE FUNCTION public.prevent_restore_when_parent_deleted_milling_insert_images();

CREATE OR REPLACE FUNCTION public.cascade_soft_delete_from_milling_insert_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (NEW.is_deleted IS NOT DISTINCT FROM OLD.is_deleted)
     AND (NEW.deleted_at IS NOT DISTINCT FROM OLD.deleted_at) THEN
    RETURN NEW;
  END IF;

  IF NEW.is_deleted = true THEN
    UPDATE public.milling_insert_images i
       SET is_deleted = true,
           deleted_at = now()
     WHERE i.tool_id = NEW.id
       AND (i.is_deleted IS DISTINCT FROM true OR i.deleted_at IS NULL);
  ELSE
    UPDATE public.milling_insert_images i
       SET is_deleted = false,
           deleted_at = NULL
     WHERE i.tool_id = NEW.id
       AND (i.is_deleted IS DISTINCT FROM false OR i.deleted_at IS NOT NULL);
  END IF;

  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_cascade_soft_delete_from_milling_insert_catalog ON public.milling_insert_catalog;

CREATE TRIGGER trg_cascade_soft_delete_from_milling_insert_catalog
AFTER UPDATE OF is_deleted, deleted_at ON public.milling_insert_catalog
FOR EACH ROW
EXECUTE FUNCTION public.cascade_soft_delete_from_milling_insert_catalog();
